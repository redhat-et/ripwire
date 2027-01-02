#pragma once

// resolve.h — P2-D one-hop type narrowing. A deterministic, conservative refinement of the §2a
// name-based resolution ladder (graph.h::buildGraph): it pins a method call to its actual receiver
// TYPE *before* the ambiguous bare-name spray, so `this->process()` no longer splits 1/k across every
// in-repo `process` — it resolves to the caller's enclosing class only. Closes ~half the [TYPE] gap
// with zero deps and zero new graph passes (it consumes the canonical scope::name map buildGraph
// already builds for E#4 qualified-call resolution).
//
// CONTRACT (do not weaken — a WRONG narrow is worse than no narrow):
//   * The narrower NEVER invents a candidate the bare ladder couldn't also reach: every returned id is a
//     real same-name DEFINITION in the canonical scope map. If a rule can't apply, it returns {} and the
//     caller degrades to the unchanged §2a ladder. Determinism: candidates come out in the canonical map's
//     insertion order (symbol-id order), exactly like byName — so the resolved graph stays byte-identical
//     run-to-run, and PageRank/serialization are unperturbed beyond the corrected edges.
//   * Only DEFINITIONS (body present) are narrowing targets — a forward declaration is never a target
//     (matches buildGraph's decl/def collapse), so a narrow can't route rank into an empty prototype.
//
// RULES (§P2-D):
//   Rule 1 — class membership (IMPLEMENTED, the ~60% case): receiver is `this`/`self` → resolve the method
//            against the caller's enclosing class (fromSymbol.scope). C++ (`this->m()`) + Python (`self.m()`).
//   Rule 2 — receiver-VARIABLE type, one hop (IMPLEMENTED): `Foo x; x.m()` / `auto x = Foo(); x->m()` →
//            resolve `m` against the variable's TYPE (`Foo`). Ingest now captures local var→type bindings
//            (`Foo x;`, `Foo* x;`, `auto x = Foo()`, `x = Foo()` for C++/ObjC; `x = Foo()` for Python;
//            `const x = new Foo()` / `x: Foo` for TS) as IngestResult::bindings; buildGraph folds them into a
//            per-scope `(from,var) → type` map, TOMBSTONING any var bound to ≥2 distinct types (conservative —
//            an ambiguous var degrades to §2a). The bound type's `Foo::m` is resolved against canonByName
//            (defs only), so a narrow can never invent an edge the bare ladder couldn't reach.
//   Rule 2b — receiver-FIELD type (IMPLEMENTED, W1-P1-12): `struct A { Foo f; void g() { f.m(); } }` →
//            resolve `m` against the FIELD's declared type (`Foo`, from the S5-E HAS-A field capture),
//            walking direct-base names when `Foo` itself doesn't define `m`. Fires only when no local
//            binding of any kind shadows the field name and the class↔field↔type fact is unambiguous
//            corpus-wide (same-named classes with conflicting same-named fields are tombstoned). C++
//            evidence only; Python/TS field receivers are chained accesses (RecvKind::None) — unchanged.
//   Rule 3 — import/include-based file narrowing (IMPLEMENTED): when a call's name is ambiguous (K same-name
//            defs across the repo) but the CALLER's file `#include`s / imports EXACTLY ONE of the files that
//            defines it, resolve to that one file's def(s) and DROP the rest — a sound narrowing that needs no
//            type/receiver info, only the include/import edges ripwire already captures (IngestResult::includes,
//            resolved file→file by basename exactly like resolveIncludeAdj). Fires ONLY when precisely ONE
//            INCLUDED file holds a candidate def (0 or ≥2 → degrade to §2a unchanged), and NEVER when the
//            caller's OWN file also holds a candidate (that is the §2a same-file tier's job — Rule 3 is a
//            purely CROSS-FILE disambiguator, so it can never override or drop a same-file resolution). The
//            returned ids are always real defs the bare ladder could also reach (the byName candidate set,
//            filtered to the one included file) — Rule 3 just picks the include-correct file's def earlier.
//            Language-agnostic (C/C++/ObjC `#include`, Py/JS/TS `import`/`from…import`, Go/Rust/Swift import)
//            because it operates on the resolved file→file include graph, not on any language's name-lookup.

#include <atomic>   // the cells of CanonSplitIndex; the flag of BuiltOnce
#include <mutex>    // std::once_flag / std::call_once — BuiltOnce
#include "model.h"
#include "infra/sortutil.h"   // sortUnique
#include "depdialect.h"    // dependencyDialect — rustInlineMods keeps the Rust dialect's module symbols
#include "langfacts.h"   // langFacts(l).aliasPeelsSmartPointer — SmartAliasPeel (lane iface-peel)
#include "pythonstdlib.h"  // isPythonStdlibModule — the stdlib-name guard on the Python layout-root fallback
#include "arch.h"        // §B1.3: relForHash — the root-relative path segment canonicalIdRelTo keys on
#include "smallvec.h"
#include "infra/namesplit.h"   // stripTemplateArgs — a C++ template-id scope's family (appendTemplateFamilyKey), a `using Base<T>::m;` qualifier (buildUsingReexports)
#include "infra/hashutil.h"       // packPair — IdentityNarrower's (fromFile, defFile) visibility memo key
#include "infra/fileSetStore.h"   // FileAdjacency, FileSetStore, buildFileClosure — the file graph's stores
#include "memguard.h"                 // guardedFileClosure
#include "infra/profileScope.h"  // PROFILE_SCOPE self-profiling — gated by PROFILE_ENABLED (off unless -DRIPWIRE_PROFILE=ON)
#include "infra/depwatch.h"     // readConfigBytes and hasEntry report to the warm snapshot's dependency log when one is armed
#include "infra/os.h"           // os::realpath / os::stat — the ancestor-config walk (#220: configs above the crawl root)
#include "infra/sharedOnce.h"   // sharedOnce — rustCrateRootsOf
#include "infra/emit.h"          // rw::emitTo — RIPWIRE_STATS's `[mem] cha_walk` line
#include "memstats.h"            // memstats::enabled — RIPWIRE_STATS gates it
#include "infra/Diagnostics.h"   // ASSUME — buildScopedRecvDecls' index-range precondition
#include "docparse.h"            // detail::readWholeFile — goModuleCensus reads each go.mod (and reports it to the warm dependency log)
#include "extentsuspect.h"       // extent::inSet with kHeadRuleLangs / kExtentClassKinds — class identity's C-family and class-kind tables

#include <algorithm>
#include <array>
#include <atomic>       // gIncludeAdjBuilds — the L3 build counter
#include <charconv>     // from_chars: the test-only chunk-size knob
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <cstdio>       // fopen/fread — workspace-only config-file evidence (go.mod / tsconfig.json), §3.2
#include <climits>      // PATH_MAX — the ancestor-config walk's realpath buffer
#include <limits>
#include <memory>
#include <mutex>        // IncludeAdjMemo — one build per ingest, shared across threads
#include <optional>
#include <ranges>       // std::views::filter — appendGoPackageEdges
#include <span>
#include <string>
#include <string_view>
#include <tuple>        // std::tie — PythonMemberSite's (fileId, byte) order
#include <type_traits>
#include <utility>
#include <vector>

namespace rw
{

// ── Path-precise #include resolution (a SOUND SameInclude tier) ─────────────────────────────────────
// The §2a resolver's file→file include graph was BASENAME-based: `#include "a.h"` matched EVERY `a.h`
// in the repo, so a cross-directory basename collision (this repo has Diagnostics.h / arch.h / a.h …)
// made the include narrow unsound (it could manufacture a confidently-wrong edge). The full written
// include path is already captured (Include::target) — path-precision UN-DISCARDS it.
//
// SOUNDNESS RULE (non-negotiable): narrow ONLY on a path-resolved fileId. A quote include `"x.h"` is
// resolved LEXICALLY relative to the includer's directory (pure string arithmetic on the SORTED,
// root-relative-or-verbatim `ing.files` paths — NO realpath, NO filesystem calls, matching
// arch.h::relForHash's determinism discipline). If a string cannot be resolved to EXACTLY ONE repo
// fileId, it contributes NOTHING to the include-set (returns kNoFile) — so it can never CAUSE a narrow.
// Angle includes `<x.h>` are external/unresolvable without compile_commands.json → left UNRESOLVED
// (never basename-matched). All functions here are PURE (deterministic; same inputs ⇒ same output).

inline constexpr std::uint32_t kNoFile = 0xFFFFFFFFu;   // "no repo file" sentinel for precise include resolution

// Collapse `.` and `..` path segments TEXTUALLY (a segment stack; `..` pops). Returns the normalized
// path, or the empty string when a `..` would escape ABOVE the path's own leading segments (an unsound
// escape → the caller treats an empty result as UNRESOLVED, never as the repo root). Lexical only: no
// realpath, no I/O — same determinism contract as relForHash. A leading '/' (absolute) is preserved;
// a trailing '/' is dropped. Empty segments (from `//` or a leading '/') and `.` segments are elided.
// PATH-NORM: the body writes into a caller's buffer, so a probe loop reuses one allocation instead of returning a
// fresh string per probe (joinNormalizeLookup below: 5.2 M calls on a warm vscode --deps, two heap strings each).
// `out` is cleared first and must not alias `path`. Returns false on an escape above the base (out left empty);
// true otherwise, including the empty result a path that normalizes to its own base yields ("a/.."), which is why
// the flag exists: lexicalNormalize below folds both into the empty string, as it always has.
inline bool lexicalNormalizeInto( std::string_view path, std::string& out )
{
    // ONE allocation, the returned string, and it is reserved: the segment list this used to build
    // (`std::vector<std::string_view> segs; segs.reserve( 8 );`) was a second heap block on a function
    // probeUpward calls ~25 times PER INCLUDE — 714,000 times on a 4,923-file Ruby tree, where the include
    // adjacency was 87 ms of a 330 ms warm run (bench/PROFILE.md). Segments are appended to `out` directly
    // and a `..` truncates it back to the previous '/', which is the same pop the vector did: `segs` could
    // only ever hold real segments (`.`, `..` and empties take the other branches), so its
    // `segs.back() != ".."` guard was invariant-true and is gone with it. `rootLen` is the prefix a `..`
    // may never eat — 1 for an absolute path, 0 for a relative one — which is what makes the two degrade
    // rules ("no-op at the filesystem root" vs "escaping above the base is unsound") one comparison.
    const bool  isAbsolute = ( !path.empty() && path.front() == '/' );
    out.clear();
    out.reserve( path.size() );
    if( isAbsolute )
    {
        out.push_back( '/' );
    }
    const std::size_t rootLen = out.size();

    std::size_t i = 0;
    while( i < path.size() )
    {
        // consume one '/'-delimited segment [i, j)
        std::size_t j = i;
        while( j < path.size() && path[j] != '/' )
        {
            ++j;
        }
        const std::string_view seg = path.substr( i, j - i );

        if( seg.empty() || seg == "." )
        {
            // `//`, leading '/', trailing '/', or a `.` component → contributes nothing.
        }
        else if( seg == ".." )
        {
            if( out.size() > rootLen )
            {
                const std::size_t cut = out.rfind( '/' );                       // pop the previous real segment
                out.resize( ( cut == std::string::npos || cut < rootLen ) ? rootLen : cut );
            }
            else if( isAbsolute )                       { /* `..` at the filesystem root is a no-op */ }
            else
            {
                out.clear();
                return false; // relative `..` escaping above the base → unsound
            }
        }
        else
        {
            if( out.size() > rootLen )
            {
                out.push_back( '/' );
            }
            out.append( seg );
        }

        i = ( j < path.size() ) ? j + 1 : j;             // skip the '/'
    }
    return true;
}

inline std::string lexicalNormalize( std::string_view path )
{
    std::string out;
    return lexicalNormalizeInto( path, out ) ? std::move( out ) : std::string();   // the empty string is this function's escape answer
}

// ── LEVER B: per-language import Step-A (string → fileId) ────────────────────────────────────────────
// The C-family SameInclude tier (below) generalizes VERBATIM to the import languages: Steps B/C
// (buildPreciseIncludeAdj / transitiveIncludeSet / rule3IncludeFile) are language-agnostic — they consume
// a resolved includer→fileId adjacency. ONLY Step-A (the string→fileId map) is language-specific, and it
// is selected by the INCLUDER's file extension via a declarative table (house-style, mirroring the
// extension→grammar and node-kind→tag tables). Each Step-A obeys the SAME soundness bar as the C tier:
// resolve to EXACTLY ONE repo fileId or degrade to kNoFile — NEVER basename-match, NEVER guess. Ambiguous
// or unresolvable → contributes nothing → the name-based §2a ladder + honest amb= still runs.
//
// SOUNDNESS VERDICT (§B.3): Python ✓, TS/JS ✓, Rust ✓ are v1-sound; Swift (whole-module, no path) is DEFERRED — its
// imports stay unresolved. Go (GO-IDENTITY) resolves at PACKAGE grain off its import bindings, not here: appendGoPackageEdges.

// The import dialect a file's imports resolve in, keyed off its extension. C-family covers the quote
// `#include`; Other (Swift/Java/C#/PHP/Markdown/…) never precise-resolves (deferred / no path in import).
// Bash/Ruby/Lua/Elixir joined at kParserVer 81 — see their Step-As below. A language that gains a Step-A moves its
// LangFacts::fileEdges to Resolved in the same commit (langfacts.h; test/archhonestcheck.sh (H) pins the fact to the index).
enum class IncludeLang : std::uint8_t { CFamily, Python, Ts, Rust, Go, Bash, Ruby, Lua, Elixir, Dart, Other };

// extension → dialect, a declarative constexpr table (NOT a scattered if-chain). Extension includes the
// leading dot; the classifier lowercases nothing (source extensions are lowercase by convention here).
inline IncludeLang includeLangOf( std::string_view path ) noexcept
{
    struct ExtLang { std::string_view ext; IncludeLang lang; };
    static constexpr ExtLang kExtLang[] =
    {
        { ".c",   IncludeLang::CFamily }, { ".cc",  IncludeLang::CFamily }, { ".cpp", IncludeLang::CFamily },
        { ".cxx", IncludeLang::CFamily }, { ".h",   IncludeLang::CFamily }, { ".hpp", IncludeLang::CFamily },
        { ".hh",  IncludeLang::CFamily }, { ".hxx", IncludeLang::CFamily }, { ".m",   IncludeLang::CFamily },
        { ".mm",  IncludeLang::CFamily },
        // The shader/CUDA trio the crawl indexes as C++ and the Python typing stub. Their files entered the
        // dependency denominator when langOfPath learned their extensions (lintrules.h), so their includer
        // dialect joins in the same change: a quote `#include "x.cuh"` is the C tier's exact relative-path
        // hit, and a stub's `import` is Python's Step-A. Without these rows they would be counted and never
        // resolve, which test/deplangscheck.sh arm (G) refuses. `.hxx` left this table with langOfPath's row while
        // the crawl admitted no `.hxx` file, and came back with it when the crawl did (A4, lane/small-fixes-0917).
        { ".metal", IncludeLang::CFamily }, { ".cu", IncludeLang::CFamily }, { ".cuh", IncludeLang::CFamily },
        { ".py",  IncludeLang::Python },    { ".pyi", IncludeLang::Python },
        { ".ts",  IncludeLang::Ts },      { ".tsx", IncludeLang::Ts },      { ".mts", IncludeLang::Ts },
        { ".cts", IncludeLang::Ts },      { ".js",  IncludeLang::Ts },      { ".jsx", IncludeLang::Ts },
        { ".mjs", IncludeLang::Ts },      { ".cjs", IncludeLang::Ts },
        // `.astro` joins for the SAME reason the shader/CUDA trio above did, in the same change that gave it a
        // langOfPath row (issue #67): it is Lang::TypeScript, so it is dependency-CAPABLE and enters the
        // dep_files= denominator — without this row it would be counted and never resolve, which
        // test/deplangscheck.sh arm (G) refuses. Its imports are ordinary relative TypeScript specifiers and
        // live in the `---` frontmatter, which is the only part of the file this build parses at all.
        { ".astro", IncludeLang::Ts },
        { ".rs",  IncludeLang::Rust },
        { ".go",  IncludeLang::Go },       // Go: the clause record cross-root via go.mod `replace` (§3.2); per spec: appendGoPackageEdges
        // kParserVer 81 — the four-language import round. Each has a SOUND Step-A below (unique-or-degrade,
        // never a basename fallback); none is deferred, because unlike a Go package path or a C# namespace,
        // each of these four names a FILE by a rule this tool can evaluate without a build system.
        { ".sh",  IncludeLang::Bash },    { ".bash", IncludeLang::Bash },  { ".zsh", IncludeLang::Bash },
        { ".rb",  IncludeLang::Ruby },    { ".rake", IncludeLang::Ruby },  { ".jbuilder", IncludeLang::Ruby },
        { ".lua", IncludeLang::Lua },
        { ".ex",  IncludeLang::Elixir },  { ".exs", IncludeLang::Elixir },
        { ".dart", IncludeLang::Dart },   // #551: a relative URI, or `package:NAME/PATH` under NAME's pubspec.yaml (resolveDartImport)
        // B6.2: `.cs` has NO entry here — it falls through to IncludeLang::Other below, DEFERRED like
        // Java (also absent) and Swift/Go-single-root: a C# namespace does not map 1:1 onto a file (one
        // namespace spans many files, one file can hold several namespaces), so there is no sound
        // string→fileId rule to write — same conservative-fall-through posture Rule 3 already requires
        // for Java. `using Foo.Bar;` is still captured (queries/csharp/tags.scm's @import.path, normalised in
        // src/ingest_importcap.h) for --uses/--deps visibility; it just never narrows an ambiguous call the
        // way a C++ `#include`/Python `import` can.
    };
    const std::size_t dot = path.rfind( '.' );
    if( dot == std::string_view::npos )
    {
        return IncludeLang::Other;
    }
    const std::string_view ext = path.substr( dot );
    for( const ExtLang& e : kExtLang )
    {
        if( e.ext == ext )
        {
            return e.lang;
        }
    }
    return IncludeLang::Other;
}

// `path` is of `dialect`, or of no include dialect at all (IncludeLang::Other: a file no row above claims).
inline bool dialectOrUnclaimed( std::string_view path, IncludeLang dialect ) noexcept
{
    const IncludeLang lang = includeLangOf( path );
    return lang == dialect || lang == IncludeLang::Other;
}

// The includer's directory (everything before the last '/'; empty when the file sits at the crawl root).
inline std::string_view includerDir( std::string_view includerPath ) noexcept
{
    const std::size_t sl = includerPath.rfind( '/' );
    return ( sl == std::string_view::npos ) ? std::string_view{} : includerPath.substr( 0, sl );
}

// A C/C++/ObjC translation-unit source (not a header): what it defines with internal linkage is visible only inside it (an
// `#include "x.cpp"` is the rare exception). Moved here from aliashop.h (its alias bind) so the value-reference resolver
// (valuerefindex.h, BX1 FIX 3: a header's `static` is visible to its includers) reads the same rule.
inline bool cxxSourceFile( std::string_view path ) noexcept
{
    const std::size_t dot = path.rfind( '.' );
    if( dot == std::string_view::npos || path.find( '/', dot ) != std::string_view::npos )
    {
        return false;
    }
    const std::string_view ext = path.substr( dot );
    for( std::string_view e : { ".c", ".cc", ".cpp", ".cxx", ".c++", ".cu", ".m", ".mm", ".C" } )
    {
        if( ext == e )
        {
            return true;
        }
    }
    return false;
}

// ── Multi-root workspace include context (§3.1) ──────────────────────────────────────────────────────
// Built by buildPreciseIncludeAdj when the IngestResult is a merged workspace (ing.fileRoot non-empty),
// nullptr otherwise (single root — every function below is then byte-identical to today). Carries:
//   * fileRoot     — fileId → root index (same-root soundness gate on labeled-index hits);
//   * absIndex     — lexicalNormalize(<root-realpath>/<rel>) → fileId: the DISK-shape probe for a quote
//                    include / relative import that lexically ESCAPES its own root (§3.1a). Unique by
//                    construction (roots are disjoint post-dedupe, nesting is a hard error);
//   * rootAbs/rootLabels — per-root realpath + label (abs-base reconstruction; angle probes §3.1b).
// One cross-root import alias mined from a config file (§3.2, decided 2026-07-11):
// a tsconfig.json `compilerOptions.paths` alias or a go.mod `replace` directive that points at a SIBLING
// workspace root. Same evidence-only posture as includes: a config alias only ever resolves to a file that
// PHYSICALLY EXISTS in the destination root (probed against absIndex, unique-or-degrade) — it can no more
// manufacture a wrong edge than the disk-shape include probe can, and it NEVER resolves by name. Only aliases
// whose destination ESCAPES their own root are kept (intra-root aliases stay external, exactly as a bare
// specifier is treated single-root — so a workspace only ever ADDS cross-root edges, never perturbs intra-root).
struct ConfigAlias
{
    std::uint32_t fromRoot = 0;      // the root whose config declared it — ONLY that root's imports consult it
    std::string   spec;              // the specifier prefix to match (TS `@svc/`, Go module path `example.com/svc`)
    std::string   absDest;           // the on-disk destination prefix the alias points at (lexically normalized)
    bool          wildcard = false;  // TS `@svc/*` / Go package prefix → the matched tail is appended to absDest
    bool          isGo     = false;  // Go: resolve to the single .go file in the dest package dir; TS: extension-probe a file
};

struct WsIncludeCtx
{
    const std::vector<std::uint32_t>*    fileRoot = nullptr;
    HashMap<std::string, std::uint32_t>  absIndex;
    std::vector<std::string>             rootAbs;
    std::vector<std::string>             rootLabels;
    std::vector<ConfigAlias>             configAliases;   // §3.2 tsconfig paths / go.mod replace evidence (empty ⇒ none)
};

// A labeled path (`<label>/rel`) with its root label and the '/' after it removed; unchanged when it does not start with the label.
inline std::string_view stripRootLabel( std::string_view labeled, std::string_view label ) noexcept
{
    if( !labeled.starts_with( label ) )
    {
        return labeled;
    }
    labeled.remove_prefix( label.size() );
    if( labeled.starts_with( '/' ) )
    {
        labeled.remove_prefix( 1 );
    }
    return labeled;
}

// Join a base directory with a relative candidate, lexically normalize (`.`/`..` collapse; `..`-escape →
// empty), and look it up in fileIndex. Returns the fileId on an EXACT hit, else kNoFile. The C-family
// quote-include primitive, factored out so every language's Step-A shares one sound join+lookup.
//
// Multi-root (ws != nullptr): fileIndex keys are LABELED paths, so three rules apply (§3.1):
//   1. a labeled-index hit counts ONLY when it lands in the includer's OWN root — a hit in another root is
//      a label-shaped coincidence (`cli/src/../../svc/x.h` normalizing onto root svc's key), NOT evidence;
//   2. a root-RELATIVE probe (empty baseDir — Python absolute imports) is anchored at the includer's own
//      root by prefixing its label (labeled keys are never bare-relative);
//   3. on a same-root miss, the DISK-shape probe reconstructs the includer's absolute directory and
//      resolves the join against absIndex — the §3.1a evidence channel for an include that genuinely
//      escapes its root on disk (sibling checkouts). Roots are disjoint, so an abs hit is unique.
//
// PATH-NORM: `relTail` is appended to `rel` (a probe loop's extension, `/index.ts`), so a caller never builds
// `rel + ext` itself, and the join and its normalized copy live in two per-thread buffers that keep their
// capacity: the probe allocates nothing once they have grown. Same join, same normalization, same lookup,
// so the answer is the one the allocating version gave.
inline std::uint32_t joinNormalizeLookup( std::string_view baseDir, std::string_view rel,
                                          const HashMap<std::string, std::uint32_t>& fileIndex,
                                          const WsIncludeCtx* ws = nullptr, std::uint32_t includerFileId = kNoFile,
                                          std::string_view relTail = {} )
{
    // rule 2: anchor a root-relative probe at the includer's own root (labels are never empty).
    std::string_view effBase = baseDir;
    const std::uint32_t incRoot = ( ws && includerFileId != kNoFile && includerFileId < ws->fileRoot->size() )
                                ? ( *ws->fileRoot )[ includerFileId ] : 0xFFFFFFFFu;
    if( ws && baseDir.empty() && incRoot != 0xFFFFFFFFu )
    {
        effBase = ws->rootLabels[ incRoot ];
    }

    struct Scratch { std::string joined, candidate; };
    thread_local Scratch scratch;   // one pair per thread; nothing below calls back into this function
    std::string& joined    = scratch.joined;
    std::string& candidate = scratch.candidate;
    joined.clear();
    if( !effBase.empty() ) { joined.append( effBase ); joined.push_back( '/' ); }
    joined.append( rel );
    joined.append( relTail );

    lexicalNormalizeInto( joined, candidate );   // empty on an escape, the old lexicalNormalize contract
    if( !candidate.empty() )
    {
        const auto it = fileIndex.find( candidate );
        if( it != fileIndex.end() )
        {
            if( !ws )
            {
                return it->second; // single root — unchanged
            }
            // rule 1: same-root hits are sound as today; a cross-root labeled hit is NOT evidence.
            if( incRoot != 0xFFFFFFFFu && ( *ws->fileRoot )[it->second] == incRoot )
            {
                return it->second;
            }
        }
        else if( !ws )
        {
            return kNoFile;
        }
    }
    if( !ws || incRoot == 0xFFFFFFFFu )
    {
        return kNoFile; // `..`-escape above the crawl root → unresolved (single root)
    }

    // rule 3 (§3.1a): the DISK-shape probe. Reconstruct the includer's absolute base directory from its
    // root realpath + its labeled dir minus the label, join, normalize, and look up the absolute index.
    const std::string_view relBase = stripRootLabel( baseDir, ws->rootLabels[ incRoot ] );
    std::string absJoined;
    absJoined.reserve( ws->rootAbs[ incRoot ].size() + relBase.size() + rel.size() + relTail.size() + 2 );
    absJoined.append( ws->rootAbs[ incRoot ] );
    if( !relBase.empty() ) { absJoined.push_back( '/' );  absJoined.append( relBase ); }
    absJoined.push_back( '/' );  absJoined.append( rel );  absJoined.append( relTail );

    const std::string absCandidate = lexicalNormalize( absJoined );
    if( absCandidate.empty() )
    {
        return kNoFile;
    }
    const auto ait = ws->absIndex.find( absCandidate );
    return ( ait == ws->absIndex.end() ) ? kNoFile : ait->second;
}

// PATH-NORM: one join + normalize for a probe LIST, `dir/rel + suffix` over many suffixes (resolveTsImport's 12
// extensions and index files, probeJsRuntimeSourceExt's source alternates). When the last segment of `rel` is a
// plain name (not empty, `.` or `..`), normalize(dir/rel + suffix) == normalize(dir/rel) + suffix for every suffix
// that adds only plain characters or plain `/name` segments: the suffix lengthens or follows a segment the
// normalizer keeps as written, and an escape is decided by the segments before it, so it stays an escape (every
// probe misses, as each one did). The base is normalized once and each probe is a copy plus a lookup. Any other
// `rel` (`.`, `..`, a trailing `/`), or a workspace (rules 1-3 read the includer's root per probe), takes
// joinNormalizeLookup per probe, the old path. One buffer per probe list; nothing per probe.
class SuffixProbe
{
public:
    SuffixProbe( std::string_view dir, std::string_view rel, const HashMap<std::string, std::uint32_t>& fileIndex,
                 const WsIncludeCtx* ws, std::uint32_t includerFileId )
        : dir_( dir ), rel_( rel ), fileIndex_( fileIndex ), ws_( ws ), includerFileId_( includerFileId )
    {
        const std::size_t    slash = rel.rfind( '/' );
        const std::string_view last = ( slash == std::string_view::npos ) ? rel : rel.substr( slash + 1 );
        fast_ = ( ws == nullptr && !last.empty() && last != "." && last != ".." );
        if( fast_ )
        {
            std::string joined;
            joined.reserve( dir.size() + 1 + rel.size() );
            if( !dir.empty() ) { joined.append( dir ); joined.push_back( '/' ); }
            joined.append( rel );
            escaped_ = !lexicalNormalizeInto( joined, buf_ );
            baseLen_ = buf_.size();
            buf_.reserve( baseLen_ + 16 );   // the longest suffix is `/index.tsx`
        }
    }

    std::uint32_t operator()( std::string_view suffix )
    {
        if( !fast_ )
        {
            return joinNormalizeLookup( dir_, rel_, fileIndex_, ws_, includerFileId_, suffix );
        }
        if( escaped_ )
        {
            return kNoFile;   // `..` above the base: the per-probe path misses on every suffix too
        }
        buf_.resize( baseLen_ );
        buf_.append( suffix );
        const auto it = fileIndex_.find( buf_ );
        return ( it == fileIndex_.end() ) ? kNoFile : it->second;
    }

private:
    std::string_view                           dir_;
    std::string_view                           rel_;
    const HashMap<std::string, std::uint32_t>& fileIndex_;
    const WsIncludeCtx*                        ws_;
    std::uint32_t                              includerFileId_;
    bool                                       fast_    = false;
    bool                                       escaped_ = false;
    std::size_t                                baseLen_ = 0;
    std::string                                buf_;   // the normalized base, then base + the current suffix
};

// Is `dir` a Python package, i.e. does it hold an indexed __init__.py? `dir` empty = the root.
inline bool pythonDirIsPackage( std::string_view dir, const HashMap<std::string, std::uint32_t>& fileIndex,
                                const WsIncludeCtx* ws, std::uint32_t includerFileId )
{
    return joinNormalizeLookup( dir, "__init__.py", fileIndex, ws, includerFileId ) != kNoFile;
}

// The module-root rule, language-neutral: the directories a non-relative import written in `dir` may also be rooted at, past
// the repo root. Two proven shapes, nothing found by scanning: (1) when `dir` belongs to a module unit (`isUnitDir`, the language's
// own test), the first ancestor outside the unit chain, its source root; an empty one is the repo root, which every caller already
// probes; (2) a `sourceDir` directory beside `dir` or any ancestor, nearest first, the conventional layout at the root or inside a
// monorepo member, and only where `sourceDir` is a plain directory outside every unit: a `sourceDir` that is itself a unit, or sits
// inside one, is a module of that unit (`import src.x`), never a place the language looks for top-level modules. An importer outside
// both shapes finds nothing here: no edge, never a guess. Depth-bounded, no walk over the index.
template< typename IsUnitDir >
inline std::vector<std::string> moduleRootCandidates( std::string_view dir, IsUnitDir&& isUnitDir, std::string_view sourceDir )
{
    std::vector<std::string> roots;
    if( isUnitDir( dir ) )
    {
        std::string_view up = dir;
        while( !up.empty() && isUnitDir( up ) )
        {
            up = includerDir( up );
        }
        if( !up.empty() )
        {
            roots.emplace_back( up );
        }
    }
    for( std::string_view up = dir;; up = includerDir( up ) )
    {
        std::string source = up.empty() ? std::string( sourceDir ) : std::string( up ) + "/" + std::string( sourceDir );
        if( !isUnitDir( up ) && !isUnitDir( source ) )
        {
            roots.push_back( std::move( source ) );
        }
        if( up.empty() )
        {
            break;
        }
    }
    return roots;
}

// Does this root hold the Python standard library itself (cpython `Lib/`)? Its `os.py` and `importlib/` are the marker: a stdlib
// name resolved there IS the stdlib module, so the stdlib-name guard below does not apply to it.
inline bool pythonRootHoldsStdlib( std::string_view root, const HashMap<std::string, std::uint32_t>& fileIndex,
                                   const WsIncludeCtx* ws, std::uint32_t includerFileId )
{
    return joinNormalizeLookup( root, "os.py", fileIndex, ws, includerFileId ) != kNoFile
        && joinNormalizeLookup( root, "importlib/__init__.py", fileIndex, ws, includerFileId ) != kNoFile;
}

// #478 src-layout, the Python layer: a module unit is a package, and the conventional source directory is `src`
// (`lib/mypkg/a.py` -> `lib`; textual, flake8 -> `src`). A FALLBACK for an absolute import `module` (dotted, no leading dots) that
// pythonProbeBases found nothing for. A stdlib-named first segment never binds through these roots (pythonstdlib.h says why),
// except at a root that holds the stdlib itself.
inline std::vector<std::string> pythonFallbackRoots( std::string_view dir, std::string_view module, const HashMap<std::string, std::uint32_t>& fileIndex,
                                                     const WsIncludeCtx* ws, std::uint32_t includerFileId )
{
    std::vector<std::string> roots = moduleRootCandidates( dir, [ & ]( std::string_view d ) { return pythonDirIsPackage( d, fileIndex, ws, includerFileId ); }, "src" );
    if( pythonstdlib::isPythonUnbindableModule( module.substr( 0, module.find( '.' ) ) ) )
    {
        std::erase_if( roots, [ & ]( const std::string& root ) { return !pythonRootHoldsStdlib( root, fileIndex, ws, includerFileId ); } );
    }
    return roots;
}

// D1: a package importing ITSELF. When the first segment of an absolute import names the importer's own top package (the directory
// directly under its chain root), the chain root is the one place that name can mean: `src/email/sender.py` writing
// `from email.templates import t` means `src/email/templates.py`, with no stdlib guard and no repo-root namesake in the way. Empty
// when the importer is not in a package, the chain ends at the repo root (tier 1 already probes it), or the name differs. A package
// that imports another project package, or a script, gets nothing here: its run mode is unknowable.
inline std::string pythonSelfChainRoot( std::string_view dir, std::string_view module, const HashMap<std::string, std::uint32_t>& fileIndex,
                                        const WsIncludeCtx* ws, std::uint32_t includerFileId )
{
    std::string_view top = dir;
    std::string_view up  = dir;
    while( !up.empty() && pythonDirIsPackage( up, fileIndex, ws, includerFileId ) )
    {
        top = up;
        up  = includerDir( up );
    }
    if( up.empty() || top.size() == up.size() )
    {
        return {};
    }
    const std::string_view first = module.substr( 0, module.find( '.' ) );
    return top.substr( up.size() + 1 ) == first ? std::string( up ) : std::string();
}

// Where a Python import is probed FIRST. Relative: its own directory only. Absolute: the repo root, and the file's own directory
// unless that is a package (#478 gap 4): Python 3 has no implicit relative import, so inside a package `import logging` never
// means the sibling logging.py. A plain script directory keeps it: it is sys.path[0] when the script runs. The layout roots
// (pythonFallbackRoots) are probed only when these find nothing, so they add edges and cannot take one away.
inline std::vector<std::string> pythonProbeBases( std::string_view dir, bool isRelative, const HashMap<std::string, std::uint32_t>& fileIndex,
                                                  const WsIncludeCtx* ws, std::uint32_t includerFileId )
{
    if( isRelative )
    {
        return { std::string( dir ) };
    }
    std::vector<std::string> bases{ std::string() };
    if( !pythonDirIsPackage( dir, fileIndex, ws, includerFileId ) )
    {
        bases.emplace_back( dir );
    }
    return bases;
}

// Does this indexed path end in the module's file? #478 gap 4: not when the tail starts INSIDE a package, because `import logging`
// never names pkg/utils/logging.py. A tail at the root or under a plain directory (`src/`, `lib/`) counts.
inline bool pythonPathIsModule( std::string_view path, std::string_view tailPy, std::string_view tailInit, const HashMap<std::string, std::uint32_t>& fileIndex )
{
    const std::size_t tailLen = samePathTail( path, tailPy ) ? tailPy.size() : samePathTail( path, tailInit ) ? tailInit.size() : 0;
    if( tailLen == 0 )
    {
        return false;
    }
    return path.size() == tailLen || fileIndex.find( std::string( path.substr( 0, path.size() - tailLen - 1 ) ) + "/__init__.py" ) == fileIndex.end();
}

// The bases a Python import is probed at, one tier at a time, each read only when the tiers before it found nothing (so a layout root
// can add an edge and never take one away): 0 the importer's own package chain root when the import names that package (D1), 1 the
// repo root and a plain script directory (or the importer's directory for a relative import), 2 the layout roots.
inline std::vector<std::string> pythonTierBases( int tier, std::string_view dir, std::string_view tail, bool isRelative,
                                                 const HashMap<std::string, std::uint32_t>& fileIndex, const WsIncludeCtx* ws, std::uint32_t includerFileId )
{
    if( tier == 1 )
    {
        return pythonProbeBases( dir, isRelative, fileIndex, ws, includerFileId );
    }
    if( isRelative )
    {
        return {};
    }
    if( tier == 2 )
    {
        return pythonFallbackRoots( dir, tail, fileIndex, ws, includerFileId );
    }
    std::string selfRoot = pythonSelfChainRoot( dir, tail, fileIndex, ws, includerFileId );
    return selfRoot.empty() ? std::vector<std::string>() : std::vector<std::string>{ std::move( selfRoot ) };
}

// #998: a uv workspace. The root pyproject.toml's `[tool.uv.workspace]` names its member directories by glob (`members`, minus
// `exclude`), and uv installs every member's package, so `from shared import MyModel` written in apps/api/ imports libs/shared/'s
// package although no tier above roots it there. Each member directory M that holds a pyproject.toml is one root: M/src when a Python
// file sits under it (the src layout: M's own tests/ and scripts/ are not installed), else M (the flat layout,
// M/shared/__init__.py). buildPythonWorkspace reads every indexed pyproject.toml once. A build backend's explicit package paths
// (hatch `packages = [...]`) are not read.
struct PythonWorkspace
{
    struct Root
    {
        std::string path;   // a member directory, or its src/ in the src layout
        std::string decl;   // the directory of the pyproject.toml whose table admits it: only an importer under it reads this root
        auto        operator<=>( const Root& ) const = default;
    };
    std::vector<Root> roots;   // sorted and unique
    [[nodiscard]] bool empty() const noexcept { return roots.empty(); }
};

// Tier 3's bases: the workspace roots, for an absolute import whose first segment is not a stdlib name (pythonstdlib.h: a member
// package named `email` does not shadow the stdlib for this rule). `dir` is the importer's directory: two workspaces side by side
// in one tree do not see each other's members.
inline std::vector<std::string> pythonWorkspaceBases( const PythonWorkspace* workspace, std::string_view dir, std::string_view tail, bool isRelative )
{
    if( workspace == nullptr || isRelative || pythonstdlib::isPythonUnbindableModule( tail.substr( 0, tail.find( '.' ) ) ) )
    {
        return {};
    }
    std::vector<std::string> bases;
    for( const PythonWorkspace::Root& root : workspace->roots )
    {
        if( root.decl.empty() || ( dir.starts_with( root.decl ) && ( dir.size() == root.decl.size() || dir[ root.decl.size() ] == '/' ) ) )
        {
            bases.push_back( root.path );
        }
    }
    std::ranges::sort( bases );
    bases.erase( std::unique( bases.begin(), bases.end() ), bases.end() );
    return bases;
}

// ── Python Step-A — SOUND. `import a` / `import pkg.mod` / `from pkg.mod import Z` / `from .rel import Z`.
// The captured target is the CLEAN module path (B0): `a`, `pkg.mod`, or a relative `.`/`.rel`/`..up`.
// Rule: dots→slashes (leading relative dots handled as `.`/`..` path steps), then probe TWO candidate
// files in a FIXED order — `mod.py` then `mod/__init__.py` — resolved relative-to-file (unless the includer's
// directory is a package and the import is absolute) and relative-to-repo-root, after the importer's own package chain root when the
// import names that package (pythonSelfChainRoot); only when those find NOTHING, the layout roots
// (pythonFallbackRoots), and only when those find nothing too, a uv workspace's member roots (`workspace`, #998; the include-adjacency build
// passes it). Resolve IFF exactly ONE distinct fileId is hit across the probes of the tier that answered; 0 or ≥2 → kNoFile
// (degrade, no guess). `mod.py` and `mod/__init__.py` are mutually exclusive for one module on disk, so the
// only ambiguity is two roots of one tier naming the same-shaped path in two dirs → degrade.
inline std::uint32_t resolvePythonImport( std::string_view includerPath, std::string_view target,
                                          const HashMap<std::string, std::uint32_t>& fileIndex,
                                          const WsIncludeCtx* ws = nullptr, std::uint32_t includerFileId = kNoFile,
                                          const PythonWorkspace* workspace = nullptr )
{
    if( target.empty() )
    {
        return kNoFile;
    }

    // Split leading dots (relative import): each leading '.' is a directory step. `.`  → this dir;
    // `..` → parent; `.rel` → this dir + `rel`. The remaining dotted tail maps '.'→'/'.
    std::size_t nDots = 0;
    while( nDots < target.size() && target[nDots] == '.' )
    {
        ++nDots;
    }
    const std::string_view tail = target.substr( nDots );   // dotted module tail after the leading dots

    // dotted tail → slash path (`pkg.mod` → `pkg/mod`). A trailing/empty tail (bare `from . import x`) is fine.
    std::string modPath;
    modPath.reserve( tail.size() );
    for( char c : tail )
    {
        modPath.push_back( c == '.' ? '/' : c );
    }

    // leading-dot prefix as path steps: `.`→"" (this dir), N dots → (N-1) × "../".
    std::string relPrefix;
    for( std::size_t k = 1; k < nDots; ++k )
    {
        relPrefix.append( "../" ); // first dot = current dir, rest = parents
    }

    const bool             isRelative = ( nDots > 0 );
    const std::string_view dir        = includerDir( includerPath );

    // probe the two candidate filenames in FIXED order for determinism (mutually exclusive on disk).
    std::string cand[ 2 ];
    cand[ 0 ] = relPrefix + modPath + ".py";
    cand[ 1 ] = relPrefix + modPath + ( modPath.empty() ? "__init__.py" : "/__init__.py" );

    std::uint32_t hit = kNoFile;
    const auto probe = [ & ]( std::string_view base, std::string_view rel )
    {
        if( rel.empty() )
        {
            return;
        }
        const std::uint32_t f = joinNormalizeLookup( base, rel, fileIndex, ws, includerFileId );
        if( f == kNoFile )
        {
            return;
        }
        if( hit == kNoFile )
        {
            hit = f; // first distinct hit
        }
        else if( f != hit )
        {
            hit = kNoFile - 1; // a SECOND distinct file → ambiguous marker (≠ any real id)
        }
    };
    const auto probeAll = [ & ]( const std::vector<std::string>& bases )
    {
        for( const std::string& c : cand )
        {
            for( const std::string& base : bases )
            {
                probe( base, c );
            }
        }
    };
    for( int tier = 0; tier < 4 && hit == kNoFile; ++tier )
    {
        probeAll( tier < 3 ? pythonTierBases( tier, dir, tail, isRelative, fileIndex, ws, includerFileId ) : pythonWorkspaceBases( workspace, dir, tail, isRelative ) );
    }
    return ( hit == kNoFile || hit == kNoFile - 1 ) ? kNoFile : hit;   // unique-or-degrade
}

// ── #478 gap 1: the SUBMODULE a from-import member names ─────────────────────────────────────────────
// `from pkg import mod` has ONE Include, `pkg`, and Python loads pkg/mod.py for it whenever pkg/__init__.py does not bind `mod`
// itself — and the file DEPENDS on pkg/mod.py whenever that file exists, because an __init__ that binds the name is the usual way
// it re-exports the submodule. So the file graph gains an edge to the module `<from-module>.<member>` names, resolved by
// resolvePythonImport exactly as `import pkg.mod` would be (same tiers, unique-or-degrade): no file → no edge, two → no edge.
// The member is the name taken FROM the module, never the local alias (`from pkg import mod as m` → pkg.mod, never pkg.m), read
// off the binds channel's Import record for the same statement: importedName "from:<member>" for a rename, else var. A plain
// `import` (importedName "module") and a wildcard (no record) name no member. `from . import x` / `from .. import x` join without
// a dot: `.` + `x` → `.x`.
struct PythonMemberSite
{
    std::uint32_t fileId;
    std::uint32_t byte;   // the from-import statement's start byte — the byte its Include is sited at (emitCapturedImport)
    std::uint32_t bind;   // index into ing.bindings
};

inline std::vector<PythonMemberSite> pythonFromImportMembers( const IngestResult& ing )
{
    std::vector<PythonMemberSite> sites;
    for( std::uint32_t i = 0; i < ing.bindings.size(); ++i )
    {
        const Binding& b = ing.bindings[ i ];
        if( b.kind == LocalBindKind::Import && b.importedName != "module" && !b.typeName.empty() && b.fileId < ing.files.size()
            && includeLangOf( rootRelPath( ing, b.fileId ) ) == IncludeLang::Python )
        {
            sites.push_back( { b.fileId, b.startByte, i } );
        }
    }
    std::sort( sites.begin(), sites.end(), []( const PythonMemberSite& a, const PythonMemberSite& b )
               { return std::tie( a.fileId, a.byte, a.bind ) < std::tie( b.fileId, b.byte, b.bind ); } );
    return sites;
}

// the distinct member files one Python from-import Include reaches, in binding order; never the includer itself. `pkgFile` is the
// file the statement's own Include resolved to (kNoFile = none), and it confines the lookup the way Python's import does (#533):
//   * <D>/__init__.py → the member is pkg's own: only <D>/<member>.py or <D>/<member>/__init__.py (unique-or-degrade), never
//     another root's pkg/<member>.py, which Python never loads for this statement. The edge is drawn even when the __init__
//     also binds <member> itself: that binding is usually the package re-exporting its own submodule (pinned by the
//     init-and-sibling arm of test/pyimportprecisecheck.sh);
//   * a plain module (util.py) → no member edge: the module wins at import time, and a util/x.py beside it is not util.x;
//   * nothing (a namespace package, an ambiguous root) → the full tiered probe of `<module>.<member>`, as `import pkg.mod` would, a
//     uv workspace's member roots included (`pyWorkspace`, #998).
inline void pythonMemberFiles( const IngestResult& ing, const std::vector<PythonMemberSite>& sites, const Include& inc, std::uint32_t pkgFile,
                               const HashMap<std::string, std::uint32_t>& fileIndex, const WsIncludeCtx* ws, const PythonWorkspace* pyWorkspace,
                               std::vector<std::uint32_t>& out )
{
    out.clear();
    std::string_view pkgDir;   // set iff the package resolved to <D>/__init__.py
    if( pkgFile != kNoFile )
    {
        const std::string_view pkgPath = rootRelPath( ing, pkgFile );
        if( pkgPath != "__init__.py" && !pkgPath.ends_with( "/__init__.py" ) )
        {
            return;   // a plain module: see above
        }
        pkgDir = includerDir( pkgPath );
    }
    const std::string_view includerPath = rootRelPath( ing, inc.fileId );
    const auto [ lo, hi ] = rw::sortutil::equalRange( sites.begin(), sites.end(), PythonMemberSite{ inc.fileId, inc.byte, 0 },
                                              []( const PythonMemberSite& a, const PythonMemberSite& b ) { return std::tie( a.fileId, a.byte ) < std::tie( b.fileId, b.byte ); } );
    std::string module;
    for( auto it = lo; it != hi; ++it )
    {
        const Binding& b = ing.bindings[ it->bind ];
        if( b.typeName != inc.target )
        {
            continue;   // a record sited at this byte that is not this statement's module
        }
        const std::string_view member = std::string_view( b.importedName ).starts_with( kPythonFromMemberMark )
                                            ? std::string_view( b.importedName ).substr( kPythonFromMemberMark.size() ) : std::string_view( b.var );
        std::uint32_t to = kNoFile;
        if( pkgFile != kNoFile )
        {
            // pkgDir is the PACKAGE's path, so the probe takes the package's identity: in a multi-root workspace its root is the
            // one the member lives in, and the importer's root would reject that hit and fall back to its own disk dir (#533).
            module.assign( member );
            module.append( ".py" );
            const std::uint32_t asModule = joinNormalizeLookup( pkgDir, module, fileIndex, ws, pkgFile );
            module.assign( member );
            module.append( "/__init__.py" );
            const std::uint32_t asPackage = joinNormalizeLookup( pkgDir, module, fileIndex, ws, pkgFile );
            to = ( asModule == kNoFile ) ? asPackage : ( asPackage == kNoFile || asPackage == asModule ) ? asModule : kNoFile;   // unique-or-degrade
        }
        else
        {
            module.assign( inc.target );
            if( module.back() != '.' )
            {
                module.push_back( '.' );
            }
            module.append( member );
            to = resolvePythonImport( includerPath, module, fileIndex, ws, inc.fileId, pyWorkspace );
        }
        if( to != kNoFile && to != inc.fileId && std::find( out.begin(), out.end(), to ) == out.end() )
        {
            out.push_back( to );
        }
    }
}

// A relative JS/TS specifier may spell the RUNTIME file its source compiles to: TypeScript's node16/nodenext
// resolution requires `import './api.js'` for `api.ts`, and a `.mjs`/`.cjs` specifier names its `.mts`/`.cts`
// source. ONE table, read by the precise include tier (resolveTsImport below) and by graph.h's named-import binder
// (resolveJsNamedImportFile), so --deps and the call binder cannot disagree about which file a runtime spelling
// names. No directory-index row: TypeScript never maps `./lib.js` onto `lib/index.ts` (verified live, tsc 7.0.2
// --traceResolution, node16/nodenext/bundler identical: "was not resolved").
//
// Two tiers, source before declaration (same trace): a stray `.d.ts`/`.d.mts`/`.d.cts` is tried ONLY when
// `sources` answers NOTHING — `./d.js` with only `d.d.ts` on disk resolves to it, but `./both.js` with BOTH
// `both.ts` and `both.d.ts` resolves to `both.ts` and never even probes the declaration (source wins outright,
// not "first written"). `sources` itself keeps the existing unique-or-degrade discipline unchanged: if two
// SOURCE alternates both exist (e.g. a tree with both `tj.ts` and `tj.tsx` for one `./tj.js` specifier), tsc's
// real resolver breaks the tie by fixed order (`tj.ts` wins, not ambiguous) — this table does not implement
// that tie-break (matches the pre-existing `.js`->{ts,tsx} row's shipped behaviour, a deliberate conservative
// choice already documented above: two real candidates degrade to unresolved rather than guess). `decl` is
// UNAMBIGUOUS by construction — TypeScript declaration files never fork on tsx/jsx, so there is exactly one
// declaration spelling per runtime extension, never a pair to degrade between.
struct JsRuntimeSourceExt
{
    std::string_view runtime;        // the emitted spelling the specifier carries
    std::string_view sources[ 2 ];   // the source spellings it may name; an empty slot is unused
    std::string_view decl;           // declaration-only fallback, tried iff `sources` found nothing at all; empty = none
};

inline constexpr JsRuntimeSourceExt kJsRuntimeSourceExts[] = {
    { ".js",  { ".ts", ".tsx" }, ".d.ts"  },
    // .jsx before .js in iteration order doesn't matter here (`ends_with(".js")` is false on a ".jsx" specifier —
    // the two runtime spellings share no suffix), but jsRuntimeSourceExtOf takes the FIRST row whose runtime
    // suffix matches, so this row still owns every ".jsx" specifier outright. Source order .tsx-then-.ts matches
    // tsc live: `./jx.jsx`->jx.tsx (only .tsx present), `./jts.jsx`->jts.ts (only .ts present). The `.d.ts`
    // fallback for a bare `.jsx` specifier is not in the archived tsc trace (its probe list only carried .js/.jsx
    // rows that already had a source hit) — it is the same single declaration-file rule as `.js` because
    // TypeScript never emits a `.d.jsx`/`.d.tsx`; kept here for that reason, not because it was traced directly.
    { ".jsx", { ".tsx", ".ts" }, ".d.ts"  },
    { ".mjs", { ".mts", {} },    ".d.mts" },
    { ".cjs", { ".cts", {} },    ".d.cts" },
};

// The row a specifier's suffix selects, or nullptr when it carries no runtime extension.
inline const JsRuntimeSourceExt* jsRuntimeSourceExtOf( std::string_view specifier ) noexcept
{
    for( const JsRuntimeSourceExt& row : kJsRuntimeSourceExts )
    {
        if( specifier.size() > row.runtime.size() && specifier.ends_with( row.runtime ) )
        {
            return &row;
        }
    }
    return nullptr;
}

// The two-tier probe `kJsRuntimeSourceExts` exists for: `runtimeExt`'s SOURCE alternates first
// (unique-or-degrade among `sources`), then — ONLY when the source tier found NOTHING at all, never when
// it is ambiguous — its single DECLARATION fallback. `seedHit` folds in a caller's own already-resolved
// candidate (an exact/literal probe of the specifier itself) under the SAME unique-or-degrade rule, so a
// caller needs no separate merge step: the returned `fileId` already accounts for it. Shared by
// resolveTsImport (below) and graph.h's resolveJsNamedImportFile, so the two-tier precedence — source
// before declaration, tsc live-verified (see kJsRuntimeSourceExts above) — and the underlying lookup
// (joinNormalizeLookup) cannot drift between the include tier and the named-import binder.
//
// Returns { fileId, ambiguous }: fileId is kNoFile on EITHER "nothing answered" or "ambiguous" — ambiguous
// says which, the same two-outcome contract resolveJsNamedImportFile already promised its own callers.
inline std::pair<std::uint32_t, bool> probeJsRuntimeSourceExt( std::string_view dir, std::string_view target,
                                                                const JsRuntimeSourceExt& runtimeExt,
                                                                const HashMap<std::string, std::uint32_t>& fileIndex,
                                                                const WsIncludeCtx* ws, std::uint32_t includerFileId,
                                                                std::uint32_t seedHit = kNoFile )
{
    // `runtimeExt` must be the row `jsRuntimeSourceExtOf( target )` itself returned — its own size guard
    // (`specifier.size() > row.runtime.size()`, just above) is what makes forming `stem` safe below; this
    // function does not re-derive `runtimeExt` from `target`, so that contract is the CALLER's to keep.
    // `seedHit` must not already be the `kNoFile - 1` ambiguous marker: it is folded in as an ordinary
    // candidate, not as a pre-existing ambiguity, and no caller has a reason to pass that sentinel in.
    EXPECTS( target.size() > runtimeExt.runtime.size(), "caller must pass runtimeExt from jsRuntimeSourceExtOf( target )" );
    EXPECTS( seedHit != kNoFile - 1, "seedHit is an ordinary candidate, never the ambiguous marker" );
    const std::string_view stem = target.substr( 0, target.size() - runtimeExt.runtime.size() );   // a view: the probe appends the extension
    std::uint32_t hit = seedHit;
    bool ambiguous = false;
    SuffixProbe lookup( dir, stem, fileIndex, ws, includerFileId );
    const auto probe = [ & ]( std::string_view extension )
    {
        const std::uint32_t candidate = lookup( extension );
        if( candidate == kNoFile ) { return; }
        if( hit != kNoFile && hit != candidate ) { ambiguous = true; }
        hit = candidate;
    };
    for( const std::string_view source : runtimeExt.sources )
    {
        if( !source.empty() )
        {
            probe( source );
        }
    }
    if( !ambiguous && hit == kNoFile && !runtimeExt.decl.empty() )
    {
        probe( runtimeExt.decl );
    }
    return { ambiguous ? kNoFile : hit, ambiguous };
}

// ── Python Step-A, SUFFIX fallback (issue #287) — for an ABSOLUTE (non-relative) spec Step-A's two bases
// (relative-to-file, relative-to-crawl-root) both miss: `import target_mod` naming an indexed
// `pkg/target_mod.py` that lives under a package directory neither base probes (no sys.path modelling —
// same limit Step-A already has). Reuses `samePathTail` (arch.h) — the SAME whole-path-COMPONENT-boundary
// suffix test already used to match a canonical id's root-relative spelling (graph.h::canonicalIdMatches)
// and a git tree path against an ingest path (crossref.h::sameTreePath) — rather than a new, looser
// matcher: `target_mod.py` hits `pkg/target_mod.py` on a real path-component boundary, never
// `xtarget_mod.py` or a bare `.py`. `fileIndex` is the same ingest-root-relative universe Step-A probes;
// unique-or-degrade exactly like Step-A's own probe (0 or ≥2 distinct fileIds hit ⇒ kNoFile).
//
// NEVER applied to a relative spec — a leading `.` fixes the base to the includer's own file, so
// suffix-scanning it would be a real loosening (matching some unrelated same-named file elsewhere in the
// tree), not a mirror of Step-A. Guarded here too (kNoFile on a relative/empty target) so a future call
// site can't skip the gate silently.
//
// CodeRabbit PR #292 finding 4052087919: this scans the WHOLE `fileIndex`, which in a MERGED multi-root
// workspace (`ripwire dir1 dir2 …`) spans every labeled root, not just the importer's own. Without a
// same-root restriction, `import target_mod` in root A could bind to the only `target_mod.py` in an
// unrelated root B — a cross-root edge with no import path or workspace configuration connecting the two
// roots, the exact kind of evidence-free cross-root hit `sameRoot()` exists elsewhere in graph.h to
// refuse. `fileRoot`/`importerFileId` are optional (both default to "no restriction") so a single-root
// caller — `fileRoot` is empty there, same convention as graph.h's own `sameRoot` — pays nothing and
// changes nothing; a multi-root caller passes both and every candidate outside the importer's root is
// filtered OUT before the unique-or-degrade count, exactly as if it were never indexed (never counted as
// the ambiguity that makes a genuinely unique same-root hit degrade to kNoFile).
inline std::uint32_t resolvePythonModuleSuffix( std::string_view target, const HashMap<std::string, std::uint32_t>& fileIndex,
                                                 const std::vector<std::uint32_t>* fileRoot = nullptr, std::uint32_t importerFileId = kNoFile )
{
    if( target.empty() || target.front() == '.' )
    {
        return kNoFile;
    }
    const bool         rootScoped = fileRoot != nullptr && !fileRoot->empty() && importerFileId < fileRoot->size();
    const std::uint32_t importerRoot = rootScoped ? ( *fileRoot )[ importerFileId ] : 0u;
    std::string modPath;
    modPath.reserve( target.size() );
    for( const char c : target )
    {
        modPath.push_back( c == '.' ? '/' : c );
    }
    const std::string tailPy   = modPath + ".py";
    const std::string tailInit = modPath + "/__init__.py";

    std::uint32_t hit = kNoFile;
    for( const auto& kv : fileIndex )
    {
        if( pythonPathIsModule( kv.first, tailPy, tailInit, fileIndex ) )
        {
            if( rootScoped && ( kv.second >= fileRoot->size() || ( *fileRoot )[ kv.second ] != importerRoot ) )
            {
                continue;   // a real path-tail hit, but in an unrelated labeled root — no import evidence connects them
            }
            if( hit == kNoFile )
            {
                hit = kv.second; // first distinct hit
            }
            else if( kv.second != hit )
            {
                return kNoFile; // a SECOND distinct file → ambiguous, never guess
            }
        }
    }
    return hit;
}

// ── TS/JS Step-A — SOUND (closest to C quote-includes). Relative specifier `./x` / `../a/b` → probe a
// FIXED extension list then index files, relative-to-includer; a BARE specifier (`react`, `lodash` — no
// leading dot) is node_modules/external → kNoFile (unresolved, never matched). Resolve IFF exactly ONE
// candidate hits; 0 or ≥2 → kNoFile (degrade).
inline std::uint32_t resolveTsImport( std::string_view includerPath, std::string_view target,
                                      const HashMap<std::string, std::uint32_t>& fileIndex,
                                      const WsIncludeCtx* ws = nullptr, std::uint32_t includerFileId = kNoFile )
{
    if( target.empty() )
    {
        return kNoFile;
    }

    static constexpr std::string_view kFileExt[]  = { ".ts", ".tsx", ".d.ts", ".js", ".jsx", ".mjs", ".cjs" };
    static constexpr std::string_view kIndexRel[] = { "/index.ts", "/index.tsx", "/index.js", "/index.jsx" };

    // bare specifier (not `.`/`./`/`../`) → external package → unresolved single-root (the angle-include analogue).
    // Multi-root (§3.2, decided 2026-07-11): a tsconfig.json `compilerOptions.paths` alias pointing at a SIBLING
    // root maps the bare specifier onto a real file in that root — probed against absIndex (disk-shape),
    // unique-or-degrade across every matching alias/extension. Never name-based; ≥2 distinct hits ⇒ kNoFile.
    if( target.front() != '.' )
    {
        if( !ws || ws->configAliases.empty() || includerFileId == kNoFile || includerFileId >= ws->fileRoot->size() )
        {
            return kNoFile;
        }
        const std::uint32_t incRoot = ( *ws->fileRoot )[ includerFileId ];
        std::uint32_t       hit     = kNoFile;
        const auto consider = [ & ]( std::uint32_t f )
        {
            if( f == kNoFile )
            {
                return;
            }
            if( hit == kNoFile )
            {
                hit = f;
            }
            else if( f != hit )
            {
                hit = kNoFile - 1; // a SECOND distinct file → ambiguous → degrade
            }
        };
        const auto probeAbs = [ & ]( const std::string& cand )
        {
            const std::string norm = lexicalNormalize( cand );
            if( norm.empty() )
            {
                return;
            }
            const auto it = ws->absIndex.find( norm );
            if( it != ws->absIndex.end() )
            {
                consider( it->second );
            }
        };
        for( const ConfigAlias& al : ws->configAliases )
        {
            if( al.isGo || al.fromRoot != incRoot )
            {
                continue;
            }
            std::string absBase;
            if( al.wildcard )
            {
                if( target.size() < al.spec.size() || target.compare( 0, al.spec.size(), al.spec ) != 0 )
                {
                    continue;
                }
                absBase = al.absDest + "/" + std::string( target.substr( al.spec.size() ) );
            }
            else
            {
                if( target != al.spec )
                {
                    continue;
                }
                absBase = al.absDest;
            }
            probeAbs( absBase );                                        // exact (specifier already carried an extension)
            for( std::string_view e : kFileExt )
            {
                probeAbs( absBase + std::string( e ) );
            }
            for( std::string_view e : kIndexRel )
            {
                probeAbs( absBase + std::string( e ) );
            }
        }
        return ( hit == kNoFile || hit == kNoFile - 1 ) ? kNoFile : hit;
    }

    const std::string_view dir = includerDir( includerPath );
    std::uint32_t hit = kNoFile;
    // `dir` and `target` are fixed for the whole probe list; only the suffix moves (SuffixProbe: one join and one
    // normalization for the list, no `target + ext` string per probe).
    SuffixProbe lookup( dir, target, fileIndex, ws, includerFileId );
    const auto probe = [ & ]( std::string_view suffix )
    {
        const std::uint32_t f = lookup( suffix );
        if( f == kNoFile )
        {
            return;
        }
        if( hit == kNoFile )
        {
            hit = f;
        }
        else if( f != hit )
        {
            hit = kNoFile - 1; // second distinct file → ambiguous
        }
    };
    // FIRST an exact hit (specifier already has an extension, e.g. `./x.js`), then the source file a runtime spelling
    // names (kJsRuntimeSourceExts, both tiers — probeJsRuntimeSourceExt above), then extension-appended, then
    // index. One accumulator for all of them (probeJsRuntimeSourceExt is SEEDED with it and folds its own
    // result back in), so a tree holding BOTH api.js and api.ts leaves `./api.js` unresolved rather than
    // guessing which module was meant.
    probe( {} );
    if( const JsRuntimeSourceExt* const runtimeExt = jsRuntimeSourceExtOf( target ) )
    {
        const auto [ extHit, extAmbiguous ] = probeJsRuntimeSourceExt( dir, target, *runtimeExt, fileIndex, ws, includerFileId, hit );
        hit = extAmbiguous ? ( kNoFile - 1 ) : extHit;
    }
    for( std::string_view e : kFileExt )
    {
        probe( e );
    }
    for( std::string_view e : kIndexRel )
    {
        probe( e );
    }
    return ( hit == kNoFile || hit == kNoFile - 1 ) ? kNoFile : hit;
}

// Read a config file's bytes (small text file; capped). Empty on any open/size/read failure — the caller
// treats an empty result as "no config" (no aliases contributed); the Rust crate roots read an empty manifest as unreadable.
// Once per config file, never on a hot path.
inline std::string readConfigBytes( const std::string& path )
{
    std::string out;
    std::FILE*  f = std::fopen( path.c_str(), "rb" );
    if( !f )
    {
        depwatch::note( depwatch::Seam::ConfigBytes, path, &out );   // unreadable reads as empty, here and when the warm snapshot repeats the read
        return out;
    }
    std::fseek( f, 0, SEEK_END );
    const long sz = std::ftell( f );
    if( sz > 0 && sz <= ( 1 << 20 ) )                                   // cap 1 MiB — config files are tiny; ignore junk
    {
        std::fseek( f, 0, SEEK_SET );
        out.resize( std::size_t( sz ) );
        const std::size_t n = std::fread( out.data(), 1, out.size(), f );
        out.resize( n );
    }
    std::fclose( f );
    depwatch::note( depwatch::Seam::ConfigBytes, path, &out );
    return out;
}

// True when `line` holds the three-quote delimiter of a TOML multi-line string of quote `q` (`"""` basic, `'''` literal) at `i`.
// starts_with on the tail, not compare( i, 3, … ): a tail shorter than 3 makes libstdc++'s compare subtract 3 from a smaller
// size_t, which the asan leg's unsigned-overflow check aborts on.
inline bool tomlTripleAt( std::string_view line, std::size_t i, char q )
{
    const char triple[] = { q, q, q };
    return line.substr( i ).starts_with( std::string_view( triple, 3 ) );
}

// The index just past the `"""` / `'''` that closes a multi-line string of quote `q` whose body is read from `i`, or npos when
// the string stays open past the line. A basic one (`"""`) escapes the next character: `\"""` is a quote and two more text
// characters; a literal one (`'''`) never does.
inline std::size_t tomlMultiLineStringEnd( std::string_view line, std::size_t i, char q )
{
    while( i < line.size() )
    {
        if( q == '"' && line[ i ] == '\\' )
        {
            i += 2;
        }
        else if( tomlTripleAt( line, i, q ) )
        {
            return i + 3;
        }
        else
        {
            ++i;
        }
    }
    return std::string_view::npos;
}

// The index just past the quote that closes a one-line string opened by quote `q` at `i` (its quotes are text: `x = "'''"`), or
// the line's size when it never closes. A basic string ("…") escapes the next character; a literal one ('…') never does.
inline std::size_t tomlOneLineStringEnd( std::string_view line, std::size_t i, char q )
{
    std::size_t close = i + 1;
    while( close < line.size() && line[ close ] != q )
    {
        close += q == '"' && line[ close ] == '\\' ? 2 : 1;
    }
    return close >= line.size() ? line.size() : close + 1;
}

// Advances `open` (0, or the quote character of a TOML multi-line string `"""…"""` / `'''…'''` still open) across one line of a
// manifest and returns true when the line STARTS inside such a string: its text is a string's body, never a `[section]` header or
// a `key = "value"` line. A `#` comment outside a string ends the scan of the line.
inline bool tomlStartsInsideString( std::string_view line, char& open )
{
    const bool  inside = open != 0;
    std::size_t i      = 0;
    if( inside )
    {
        i = tomlMultiLineStringEnd( line, 0, open );
        if( i == std::string_view::npos )
        {
            return inside;
        }
        open = 0;
    }
    while( i < line.size() && line[ i ] != '#' )
    {
        const char c = line[ i ];
        if( c != '"' && c != '\'' )
        {
            ++i;
        }
        else if( !tomlTripleAt( line, i, c ) )
        {
            i = tomlOneLineStringEnd( line, i, c );
        }
        else
        {
            i = tomlMultiLineStringEnd( line, i + 3, c );
            if( i == std::string_view::npos )
            {
                open = c;
                break;
            }
        }
    }
    return inside;
}

// (Moved from graph.h for the Rust crate roots below; graph.h includes this header.) Every `name = "x"` line (or `key = "x"` for another key: the --for re-export rows read `[lib] path`) of a TOML text's `[section]` tables listed in `sections`, appended to `out` (a bare line scan: a
// dotted key, an inline table or a multi-line string is not read, which can only miss a name, never invent one).
inline void tomlSectionNames( std::string_view text, std::initializer_list<std::string_view> sections, std::vector<std::string>& out,
                              std::string_view key = "name" )
{
    bool inSection = false;
    char open      = 0;   // the quote of a multi-line string being read
    while( !text.empty() )
    {
        const std::size_t end  = text.find( '\n' );
        std::string_view  line = text.substr( 0, end );
        text = end == std::string_view::npos ? std::string_view() : text.substr( end + 1 );
        line.remove_prefix( std::min( line.find_first_not_of( " \t\r" ), line.size() ) );
        if( tomlStartsInsideString( line, open ) )
        {
            continue;
        }
        if( line.starts_with( '[' ) )
        {
            inSection = std::ranges::any_of( sections, [ & ]( std::string_view h ) { return line.starts_with( h ); } );
            continue;
        }
        if( !inSection || !line.starts_with( key ) )
        {
            continue;
        }
        line.remove_prefix( key.size() );
        line.remove_prefix( std::min( line.find_first_not_of( " \t" ), line.size() ) );
        if( !line.starts_with( '=' ) )
        {
            continue;
        }
        line.remove_prefix( 1 );
        line.remove_prefix( std::min( line.find_first_not_of( " \t" ), line.size() ) );
        if( line.size() < 2 || ( line.front() != '"' && line.front() != '\'' ) )
        {
            continue;
        }
        const std::size_t close = line.find( line.front(), 1 );
        if( close != std::string_view::npos && close > 1 )
        {
            out.emplace_back( line.substr( 1, close - 1 ) );
        }
    }
}

// The quoted strings of one TOML array value that starts at `value` (`["a", 'b']`, possibly over several lines of `text`): every
// string up to the bracket that closes the array, comments skipped. Appended to `out` with `prefix` (`!` for an exclude) once that
// bracket is found: an array that never closes names nothing.
inline void tomlStringArray( std::string_view value, std::string_view prefix, std::vector<std::string>& out )
{
    const std::size_t open = value.find( '[' );
    if( open == std::string_view::npos )
    {
        return;
    }
    std::vector<std::string> read;
    int                      depth = 0;
    for( std::size_t i = open; i < value.size(); ++i )
    {
        const char c = value[ i ];
        if( c == '#' )
        {
            const std::size_t eol = value.find( '\n', i );
            i = eol == std::string_view::npos ? value.size() : eol;
        }
        else if( c == '[' || c == ']' )
        {
            depth += c == '[' ? 1 : -1;
            if( depth == 0 )
            {
                out.insert( out.end(), read.begin(), read.end() );
                return;
            }
        }
        else if( c == '"' || c == '\'' )
        {
            const std::size_t close = value.find( c, i + 1 );
            if( close == std::string_view::npos )
            {
                return;
            }
            if( close > i + 1 )
            {
                read.push_back( std::string( prefix ) + std::string( value.substr( i + 1, close - i - 1 ) ) );
            }
            i = close;
        }
    }
}

// `[tool.uv.workspace]`'s member globs, its `exclude` globs after them as `!glob` (WorkspaceDecl reads a later `!glob` as an exclusion);
// empty when the file declares no uv workspace. Only that table is read; a key is matched at the start of its line,
// and a line inside a multi-line string is text (tomlStartsInsideString).
inline std::vector<std::string> uvWorkspaceGlobs( std::string_view toml )
{
    std::vector<std::string> members, excludes;
    bool                     inTable = false;
    char                     open    = 0;   // the quote of a multi-line string being read
    for( std::size_t at = 0; at < toml.size(); )
    {
        const std::size_t eol  = std::min( toml.find( '\n', at ), toml.size() );
        std::string_view  line = toml.substr( at, eol - at );
        at = eol + 1;
        if( tomlStartsInsideString( line, open ) )
        {
            continue;
        }
        while( !line.empty() && ( line.front() == ' ' || line.front() == '\t' ) ) { line.remove_prefix( 1 ); }
        if( line.starts_with( '[' ) )
        {
            const std::size_t close = line.find( ']' );
            std::string_view  head  = close == std::string_view::npos ? std::string_view{} : line.substr( 1, close - 1 );
            while( !head.empty() && head.front() == ' ' ) { head.remove_prefix( 1 ); }
            while( !head.empty() && head.back() == ' ' ) { head.remove_suffix( 1 ); }
            inTable = !line.starts_with( "[[" ) && head == "tool.uv.workspace";
            continue;
        }
        if( !inTable )
        {
            continue;
        }
        for( const auto& [ key, list, prefix ] : { std::tuple<std::string_view, std::vector<std::string>*, std::string_view>{ "members", &members, "" },
                                                   { "exclude", &excludes, "!" } } )
        {
            std::string_view rest = line;
            if( !rest.starts_with( key ) )
            {
                continue;
            }
            rest.remove_prefix( key.size() );
            while( !rest.empty() && ( rest.front() == ' ' || rest.front() == '\t' ) ) { rest.remove_prefix( 1 ); }
            if( rest.starts_with( '=' ) )
            {
                tomlStringArray( toml.substr( std::size_t( rest.data() - toml.data() ) ), prefix, *list );
            }
        }
    }
    if( members.empty() )
    {
        return {};
    }
    members.insert( members.end(), excludes.begin(), excludes.end() );
    return members;
}

// ── Rust Step-A — SOUND (mod x; sound; use crate::… sound-by-degrade). The captured target is either
// `mod:x` (a body-less `mod x;` declaration, B0) or a `use` path (`crate::a::b`, `super::x`, `self::y::Z`).
// RUST-ROOTS-A (reports/rust-use-check.md): every rule reads the INCLUDER's own module, by Rust's module-file rule.
//   * A file's MODULE DIRECTORY (rustModuleDir) holds its child modules: a `mod.rs` or a crate root owns its own directory,
//     any other `a.rs` is module `a`, whose children live in `a/` (Rust 2018). `mod:x` → `x.rs` OR `x/mod.rs` there (F2:
//     `mod b;` in `src/a.rs` is `src/a/b.rs`, and `src/b.rs` only when neither `src/a/b.rs` nor `src/a/b/mod.rs` exists: the
//     `#[path]` shape); `self::` is that directory; each `super::` climbs one
//     module (F3: `super::` in `src/a/x.rs` is module `a` = `src/a`, not `src/`), never above the crate root.
//   * `use crate::a::b` → the includer's OWN crate root directory (F1, RustCrateRoots: the nearest Cargo.toml's target the
//     file belongs to, `[lib] path` / `[[bin]] path` honoured), never another crate's.
//   * TWO TIERS, unique-or-degrade inside each, never across: the full path as a module file (`a/b.rs`, `a/b/mod.rs`)
//     first; only when neither exists, the parent module's file (`a.rs`, `a/mod.rs`: b an item in module a; for a one-segment
//     `super::x`, the parent module's own file). Which trailing segment is a module is not decidable source-only, but a file
//     at the full path IS that module, so it is the dependency (SUBMODULE); the parent stays the lower tier.
//   * A brace group (`crate::a::{b, c as d, self}`) is flattened by flattenRustUseTree and each member resolves on its own
//     (resolveRustUseTree); an `as` rename resolves the path it renames. resolveRustImport itself still takes one path.

// The directory a Rust file's child modules live in (its `mod x;` / `self::` base). `isCrateRoot` = the file is a crate
// root known from its manifest (`src/bin/x.rs`, `[lib] path = "src/gpui.rs"`); `lib.rs`, `main.rs` and `mod.rs` own their
// directory by name.
inline std::string rustModuleDir( std::string_view path, bool isCrateRoot )
{
    const std::string_view dir  = includerDir( path );
    std::string_view       stem = dir.empty() ? path : path.substr( dir.size() + 1 );
    if( stem.ends_with( ".rs" ) )
    {
        stem.remove_suffix( 3 );
    }
    if( isCrateRoot || stem == "mod" || stem == "lib" || stem == "main" )
    {
        return std::string( dir );
    }
    return dir.empty() ? std::string( stem ) : std::string( dir ) + "/" + std::string( stem );
}

// An inline `mod name { … }` of a Rust file: its body spans [start, end). (A body-less `mod name;` is a module symbol too;
// its span holds no directive, so it never enters a chain.)
struct InlineMod
{
    std::uint32_t start = 0;
    std::uint32_t end   = 0;
    std::string   name;
};

// Every Rust file's inline modules, per file, outermost first (by start; queries/rust/tags.scm `@definition.module`: a module is
// the one Rust SymKind::Other). THE one reader of those spans: forreexport.h's module paths and the import probe's
// `super::` / `mod x;` depth both use it. Empty when the tree has no Rust module symbol, else sized files.size().
inline std::vector<std::vector<InlineMod>> rustInlineMods( const IngestResult& ing )
{
    std::vector<std::vector<InlineMod>> out;
    for( const Symbol& s : ing.symbols )
    {
        if( s.kind == SymKind::Other && dependencyDialect( s.lang ) == DepDialect::Rust && s.fileId < ing.files.size() && s.endByte > s.sigStartByte )
        {
            if( out.empty() )
            {
                out.resize( ing.files.size() );
            }
            out[ s.fileId ].push_back( InlineMod{ s.sigStartByte, s.endByte, s.name } );
        }
    }
    for( std::vector<InlineMod>& inl : out )
    {
        std::ranges::sort( inl, []( const InlineMod& a, const InlineMod& b ) { return a.start != b.start ? a.start < b.start : a.end > b.end; } );
    }
    return out;
}

// The names of the inline modules among `inl` (one file's, outermost first) whose body holds `byte`, outermost first, appended to
// `out`. The one chain walk: the import probe's inline depth and forreexport.h's module path both read it.
inline void rustInlineChain( const std::vector<InlineMod>& inl, std::uint32_t byte, std::vector<std::string_view>& out )
{
    for( const InlineMod& m : inl )
    {
        if( m.start < byte && byte < m.end )
        {
            out.push_back( m.name );
        }
    }
}

// Per-file Rust crate roots (F1): which crate a `.rs` file is compiled in, read from the nearest Cargo.toml above it.
// A manifest's targets: `[lib] path` (default `src/lib.rs`), `src/main.rs`, each `[[bin]] path`, `build.rs`, and Cargo's
// auto-discovered directories `src/bin/`, `tests/`, `examples/`, `benches/` (each file there a root; `<dir>/<name>/main.rs` a
// root whose sub-files are its modules). A file belongs to the target whose root directory is the longest prefix of its path.
// No manifest above the file: the nearest ancestor directory holding `lib.rs`/`main.rs`. A manifest that cannot be read, or
// a file no target covers: no root (`crate::` degrades), never another crate's root. Contiguous: one u32 + one byte per file.
struct RustCrateRoots
{
    std::vector<std::string>            dirs;      // distinct crate-root directories ("" = the tree root)
    std::vector<std::uint32_t>          dirOf;     // file -> index into dirs; kNoFile = no crate root (crate:: degrades)
    std::vector<char>                   isRoot;    // file -> 1 when the file is itself a crate root (it owns its directory)
    std::vector<std::vector<InlineMod>> inlineOf;  // file -> its inline `mod { }` bodies, outermost first; empty when the tree has none
    std::vector<std::string>            libNames;  // dirs[ i ] -> the name a path spells the library crate rooted there by; "" = no library there, or no name read

    [[nodiscard]] bool empty() const noexcept { return dirOf.empty(); }

    // The name of the library crate rooted in `dir`, file `f`'s own directory; "" when `f`'s target is rooted elsewhere (a `lib.rs` that is a plain module).
    std::string_view libNameIn( std::string_view dir, std::uint32_t f ) const
    {
        const std::uint32_t d = f < dirOf.size() ? dirOf[ f ] : kNoFile;
        return d < dirs.size() && dirs[ d ] == dir ? std::string_view( libNames[ d ] ) : std::string_view();
    }

    // The names of the inline modules whose body holds `byte` of file `f`, outermost first, appended to `out` (the module a
    // directive sits in: `mod tests { use super::*; }`, `mod outer { mod inner; }`).
    void inlineChainAt( std::uint32_t f, std::uint32_t byte, std::vector<std::string_view>& out ) const
    {
        if( f < inlineOf.size() )
        {
            rustInlineChain( inlineOf[ f ], byte, out );
        }
    }
};

// The nearest manifest above a directory ("" or "a/b/" → index into the manifests, kNoFile = none), memoized per directory: the
// files of one directory (contiguous in the sorted file list) share one answer, and every level a walk visits is kept.
class NearestManifest
{
public:
    explicit NearestManifest( const HashMap<std::string, std::uint32_t>& manifestAt ) : m_manifestAt( manifestAt ) {}

    std::uint32_t operator()( std::string_view dir )
    {
        if( m_haveLast && dir == m_lastDir )
        {
            return m_lastFound;
        }
        std::uint32_t found = kNoFile;
        m_visited.clear();
        for( std::string_view d = dir;; )
        {
            m_key.assign( d );
            if( const auto it = m_manifestAt.find( m_key ); it != m_manifestAt.end() )
            {
                found = it->second;
                break;
            }
            if( const auto it = m_memo.find( m_key ); it != m_memo.end() )
            {
                found = it->second;
                break;
            }
            m_visited.push_back( d );
            if( d.empty() )
            {
                break;
            }
            const std::size_t up = d.size() > 1 ? d.rfind( '/', d.size() - 2 ) : std::string_view::npos;   // "a/b/" → "a/"; "a/" → ""
            d                    = up == std::string_view::npos ? std::string_view() : d.substr( 0, up + 1 );
        }
        for( const std::string_view d : m_visited )
        {
            m_memo.try_emplace( std::string( d ), found );
        }
        m_lastDir   = std::string( dir );
        m_lastFound = found;
        m_haveLast  = true;
        return found;
    }

private:
    const HashMap<std::string, std::uint32_t>& m_manifestAt;
    HashMap<std::string, std::uint32_t>        m_memo;
    std::string                                m_lastDir, m_key;
    std::uint32_t                              m_lastFound = kNoFile;
    bool                                       m_haveLast  = false;
    std::vector<std::string_view>              m_visited;
};

// True when a line of the TOML `text` opens the section `header` (`[package]`, `[workspace]`), a trailing comment allowed.
inline bool tomlHasSection( std::string_view text, std::string_view header )
{
    char open = 0;   // the quote of a multi-line string being read
    for( std::size_t at = 0; at < text.size(); )
    {
        const std::size_t end  = std::min( text.find( '\n', at ), text.size() );
        std::string_view  line = text.substr( at, end - at );
        line.remove_prefix( std::min( line.find_first_not_of( " \t\r" ), line.size() ) );
        if( !tomlStartsInsideString( line, open ) && line.starts_with( header ) )
        {
            return true;
        }
        at = end + 1;
    }
    return false;
}

// What a path calls the library of the package this Cargo.toml describes: `[lib] name`, else `[package] name`, `-` read as `_`; "" when it gives neither.
inline std::string rustLibraryName( std::string_view manifest )
{
    std::vector<std::string> names;
    tomlSectionNames( manifest, { "[lib]" }, names );
    tomlSectionNames( manifest, { "[package]" }, names );
    std::string name = names.empty() ? std::string() : std::move( names.front() );
    std::ranges::replace( name, '-', '_' );
    return name;
}

// One Cargo.toml as the crate roots read it.
struct RustManifest
{
    std::string              dir;              // the manifest's directory with its trailing '/' ("" = the tree root)
    std::vector<std::string> roots;            // explicit root files: [lib] path, src/main.rs, [[bin]] path, build.rs
    std::string              libRoot;          // the library's root file among them; "" when there is none
    std::string              libName;          // what a path calls it: `[lib] name`, else `[package] name`, `-` as `_`
    bool                     unreadable = false;
};

inline RustManifest readRustManifest( const std::string& mdir, const std::string& text, const HashMap<std::string, std::uint32_t>& fileIndex )
{
    RustManifest m;
    m.dir        = mdir;
    // an unreadable (or empty) manifest names no target we can trust: its files degrade. So does a VIRTUAL workspace (a
    // `[workspace]` with no `[package]`): it is a boundary, but it builds nothing itself, so an incidental src/lib.rs beside it is no
    // target and its `crate::` paths have no root.
    m.unreadable = text.empty() || ( tomlHasSection( text, "[workspace]" ) && !tomlHasSection( text, "[package]" ) );
    if( !m.unreadable )
    {
        std::vector<std::string> lib, bins, build;
        tomlSectionNames( text, { "[lib]" }, lib, "path" );
        tomlSectionNames( text, { "[[bin]]" }, bins, "path" );
        tomlSectionNames( text, { "[package]" }, build, "build" );
        const auto add = [ & ]( std::string_view written )
        {
            if( std::string p = lexicalNormalize( mdir + std::string( written ) ); !p.empty() && fileIndex.contains( p ) )
            {
                m.roots.push_back( std::move( p ) );
            }
        };
        add( lib.empty() ? std::string_view( "src/lib.rs" ) : std::string_view( lib.front() ) );
        if( !m.roots.empty() )
        {
            m.libRoot = m.roots.front();
            m.libName = rustLibraryName( text );
        }
        add( "src/main.rs" );
        for( const std::string& b : bins )
        {
            add( b );
        }
        add( build.empty() ? std::string_view( "build.rs" ) : std::string_view( build.front() ) );
    }
    return m;
}

inline RustCrateRoots buildRustCrateRoots( const IngestResult& ing, const HashMap<std::string, std::uint32_t>& fileIndex )
{
    RustCrateRoots rr;
    const auto     F = std::uint32_t( ing.files.size() );
    HashMap<std::string, std::uint32_t> manifestAt;   // directory with its trailing '/' ("" = the tree root) -> manifests index
    std::vector<RustManifest>           manifests;
    bool                                anyRs = false;
    const auto has = [ & ]( const std::string& p ) { return fileIndex.contains( p ); };
    for( std::uint32_t f = 0; f < F; ++f )
    {
        const std::string_view rel = rootRelPath( ing, f );
        anyRs = anyRs || rel.ends_with( ".rs" );
        if( rel != "Cargo.toml" && !rel.ends_with( "/Cargo.toml" ) )
        {
            continue;
        }
        const std::string mdir = std::string( rel.substr( 0, rel.size() - 10 ) );
        manifestAt.try_emplace( mdir, std::uint32_t( manifests.size() ) );
        manifests.push_back( readRustManifest( mdir, readConfigBytes( diskPath( ing, f ) ), fileIndex ) );
    }
    if( !anyRs )
    {
        return rr;
    }
    HashMap<std::string, std::uint32_t> dirId;
    const auto internDir = [ & ]( std::string_view d ) -> std::uint32_t
    {
        const auto [ it, fresh ] = dirId.try_emplace( std::string( d ), std::uint32_t( rr.dirs.size() ) );
        if( fresh )
        {
            rr.dirs.emplace_back( d );
            rr.libNames.emplace_back();
        }
        return it->second;
    };
    rr.dirOf.assign( F, kNoFile );
    rr.isRoot.assign( F, 0 );
    rr.inlineOf = rustInlineMods( ing );
    std::string probe;
    NearestManifest nearestManifest( manifestAt );
    for( std::uint32_t f = 0; f < F; ++f )
    {
        const std::string_view rel = rootRelPath( ing, f );
        if( !rel.ends_with( ".rs" ) )
        {
            continue;
        }
        // the nearest manifest above the file
        const std::uint32_t mi   = nearestManifest( rel.substr( 0, rel.rfind( '/' ) == std::string_view::npos ? 0 : rel.rfind( '/' ) + 1 ) );
        const RustManifest* m    = mi == kNoFile ? nullptr : &manifests[ mi ];
        const std::string_view mdir = m == nullptr ? std::string_view() : std::string_view( m->dir );
        if( m == nullptr )   // no manifest: the nearest ancestor directory holding lib.rs / main.rs
        {
            for( std::string_view d = includerDir( rel );; d = includerDir( d ) )
            {
                const std::string pre = d.empty() ? std::string() : std::string( d ) + "/";
                if( has( pre + "lib.rs" ) || has( pre + "main.rs" ) )
                {
                    rr.dirOf[ f ]  = internDir( d );
                    rr.isRoot[ f ] = static_cast<char>( rel == pre + "lib.rs" || rel == pre + "main.rs" );
                    break;
                }
                if( d.empty() )
                {
                    break;
                }
            }
            continue;
        }
        if( m->unreadable )
        {
            continue;
        }
        if( std::ranges::find( m->roots, rel ) != m->roots.end() )
        {
            rr.dirOf[ f ]  = internDir( includerDir( rel ) );
            rr.isRoot[ f ] = 1;
            if( rel == m->libRoot )
            {
                rr.libNames[ rr.dirOf[ f ] ] = m->libName;
            }
            continue;
        }
        const std::string_view rest = rel.substr( mdir.size() );
        bool                   auto_ = false;
        for( const std::string_view a : { std::string_view( "src/bin/" ), std::string_view( "tests/" ), std::string_view( "examples/" ),
                                          std::string_view( "benches/" ) } )
        {
            if( !rest.starts_with( a ) )
            {
                continue;
            }
            auto_                     = true;
            const std::string_view sub = rest.substr( a.size() );
            const std::size_t      sl  = sub.find( '/' );
            std::string            autoDir( rel.substr( 0, mdir.size() + a.size() - 1 ) );
            if( sl == std::string_view::npos )   // `tests/x.rs`: its own crate root
            {
                rr.dirOf[ f ]  = internDir( autoDir );
                rr.isRoot[ f ] = 1;
                break;
            }
            probe = autoDir + "/" + std::string( sub.substr( 0, sl ) );
            if( has( probe + "/main.rs" ) )   // `src/bin/x/main.rs` and its modules
            {
                rr.dirOf[ f ]  = internDir( probe );
                rr.isRoot[ f ] = static_cast<char>( sub.substr( sl + 1 ) == "main.rs" );
            }
            else   // `tests/common/mod.rs`: a module of a root in the directory
            {
                rr.dirOf[ f ] = internDir( autoDir );
            }
            break;
        }
        if( auto_ )
        {
            continue;
        }
        std::size_t best = std::string_view::npos;   // the target whose root directory is the longest prefix of the file's path
        for( const std::string& r : m->roots )
        {
            const std::string_view d = includerDir( r );
            if( ( d.empty() || ( rel.size() > d.size() && rel.starts_with( d ) && rel[ d.size() ] == '/' ) )
                && ( best == std::string_view::npos || d.size() > best ) )
            {
                best          = d.size();
                rr.dirOf[ f ] = internDir( d );
            }
        }
    }
    return rr;
}

// The run's crate-root table: built once per IngestResult (it re-reads every Cargo.toml) and shared by the file graph, the call
// narrow and the containment cut. `fileIndex` is the caller's normalized path -> file id index (every caller builds the same one).
inline const RustCrateRoots& rustCrateRootsOf( const IngestResult& ing, const HashMap<std::string, std::uint32_t>& fileIndex )
{
    return sharedOnce( ing.rustCrateRoots, [ & ] { return std::make_shared<const RustCrateRoots>( buildRustCrateRoots( ing, fileIndex ) ); } );
}

// The normalized root-relative path -> file id index (the keys buildPreciseIncludeAdj probes on).
inline HashMap<std::string, std::uint32_t> normalizedFileIndex( const IngestResult& ing )
{
    HashMap<std::string, std::uint32_t> files;
    files.reserve( ing.files.size() );
    for( std::uint32_t f = 0; f < ing.files.size(); ++f )
    {
        files.emplace( lexicalNormalize( rootRelPath( ing, f ) ), f );
    }
    return files;
}

// normalizedFileIndex, built on first use: a caller that may find the run's crate-root table already built pays for the index only
// when it needs one.
class LazyFileIndex
{
public:
    explicit LazyFileIndex( const IngestResult& ing ) : m_ing( ing ) {}
    const HashMap<std::string, std::uint32_t>& operator()()
    {
        if( m_index.empty() )
        {
            m_index = normalizedFileIndex( m_ing );
        }
        return m_index;
    }

private:
    const IngestResult&                 m_ing;
    HashMap<std::string, std::uint32_t> m_index;
};

inline const RustCrateRoots& rustCrateRootsOf( const IngestResult& ing, LazyFileIndex& fileIndex )
{
    return ing.rustCrateRoots ? *ing.rustCrateRoots : rustCrateRootsOf( ing, fileIndex() );
}

// The deepest brace nesting flattenRustUseTree reads. Real code nests a use tree about 4 deep; each level copies the growing prefix, so an
// unbounded tree costs quadratic memory and time (30000 levels: 11 s) and one stack frame per level.
inline constexpr unsigned kMaxRustUseTreeDepth = 32;

// Flattens a Rust `use` tree into its leaf paths, appended to `out`: `crate::a::{b, c::{d, self}, e as f, *}` → `crate::a::b`,
// `crate::a::c::d`, `crate::a::c`, `crate::a::e`, `crate::a::*`. An `as` rename keeps the path it renames. False on a shape it does
// not read (unbalanced braces, a leaf that is not one path, nesting deeper than kMaxRustUseTreeDepth), and then `out` gets nothing from this tree.
inline bool flattenRustUseTree( std::string_view tree, const std::string& prefix, std::vector<std::string>& out, unsigned depthSoFar = 0 )
{
    if( depthSoFar > kMaxRustUseTreeDepth )   // a tree this deep is not read, like an unbalanced one: it draws nothing
    {
        return false;
    }
    const auto trim = []( std::string_view s )
    {
        s.remove_prefix( std::min( s.find_first_not_of( " \t\r\n" ), s.size() ) );
        s = namesplit::trimTrailing( s, " \t\r\n" );
        return s;
    };
    const auto join = [ & ]( std::string_view tail )
    {
        return prefix.empty() ? std::string( tail ) : prefix + "::" + std::string( tail );
    };
    tree = trim( tree );
    const std::size_t open = tree.find( '{' );
    if( open == std::string_view::npos )
    {
        if( tree.find_first_of( "}," ) != std::string_view::npos )
        {
            return false;
        }
        std::string_view       path = tree;
        const std::size_t      ws   = tree.find_first_of( " \t\r\n" );
        if( ws != std::string_view::npos )   // `p as q` → p; anything else with a space is not read
        {
            const std::string_view tail = trim( tree.substr( ws ) );
            if( !tail.starts_with( "as" ) || tail.size() < 3 || std::string_view( " \t\r\n" ).find( tail[ 2 ] ) == std::string_view::npos
                || trim( tail.substr( 2 ) ).find_first_of( " \t\r\n" ) != std::string_view::npos )
            {
                return false;
            }
            path = tree.substr( 0, ws );
        }
        if( path.empty() || ( path == "self" && prefix.empty() ) )
        {
            return false;
        }
        out.push_back( path == "self" ? prefix : join( path ) );
        return true;
    }
    if( tree.back() != '}' )
    {
        return false;
    }
    std::string_view head = trim( tree.substr( 0, open ) );
    if( head.ends_with( "::" ) )
    {
        head.remove_suffix( 2 );
    }
    else if( !head.empty() )
    {
        return false;
    }
    const std::string      inner  = head.empty() ? prefix : join( head );
    const std::string_view body   = tree.substr( open + 1, tree.size() - open - 2 );
    int                    depth  = 0;
    std::size_t            start  = 0;
    bool                   ok     = true;
    for( std::size_t i = 0; i <= body.size() && ok; ++i )
    {
        const char c = i < body.size() ? body[ i ] : ',';
        depth += c == '{' ? 1 : c == '}' ? -1 : 0;
        if( depth < 0 )
        {
            return false;
        }
        if( c == ',' && depth == 0 )
        {
            if( const std::string_view member = trim( body.substr( start, i - start ) ); !member.empty() )   // a trailing comma
            {
                ok = flattenRustUseTree( member, inner, out, depthSoFar + 1 );
            }
            start = i + 1;
        }
    }
    return ok && depth == 0;
}

// One unique-or-degrade probe set: every candidate file folds into `hit`; a second DISTINCT file makes it ambiguous.
struct RustProbe
{
    const HashMap<std::string, std::uint32_t>& fileIndex;
    const WsIncludeCtx*                        ws;
    std::uint32_t                              includerFileId;
    std::uint32_t                              hit = kNoFile;

    void operator()( std::string_view base, const std::string& rel )
    {
        const std::uint32_t f = joinNormalizeLookup( base, rel, fileIndex, ws, includerFileId );
        if( f == kNoFile )
        {
            return;
        }
        hit = hit == kNoFile || hit == f ? f : kNoFile - 1;   // a second distinct file → ambiguous
    }
    [[nodiscard]] bool          any() const noexcept { return hit != kNoFile; }
    [[nodiscard]] std::uint32_t result() const noexcept { return hit == kNoFile - 1 ? kNoFile : hit; }
};

// Where a Rust directive sits: its crate (F1) and the inline modules around it. `crateRootDir`/`hasCrateRoot`: the includer's
// crate root directory (no locatable root: `crate::` degrades); `isCrateRoot`: the file is itself a crate root (owns its
// directory); `inlineMods`: the names of the inline `mod x { }` bodies holding the directive, outermost first (empty at file
// level). Inside them `self::` is the inline module and the first `super::`s climb inside the file (a path written after them is read from the module they reach, in that module's directory; an item of the file itself draws no edge), and a `mod y;` lives in the inline module's directory.
struct RustSite
{
    std::string_view                  crateRootDir;
    bool                              hasCrateRoot = false;
    bool                              isCrateRoot  = false;
    std::span<const std::string_view> inlineMods;
};

// The anchor of a `use` path: the directory of the module it names and the index of the first segment after it.
// `crate` → the includer's crate root; `self` → the includer's module directory; each leading `super` climbs one
// module, never above the crate root (a crate root, `lib.rs` or `main.rs`, has no parent). The first `inlineMods.size()`
// `super`s name modules INSIDE the file (an inline `mod tests`' `super` is the file's module itself), and `self` inside one is
// that inline module: neither names another file, but the path written after them is read from the module they reach (inFile: its
// directory is the base, and the parent-file probe of a bare `super::x` is skipped, since the parent is this file). ok=false: not an in-tree anchor.
struct RustAnchor
{
    std::string base;
    std::size_t first       = 1;
    bool        atCrateRoot = false;
    bool        inFile      = false;   // base is a module INSIDE the includer's file (an inline module, or the file's own module via `super`)
    bool        ok          = false;
};

// The directory of the module holding a directive that sits inside inline modules: the file's module directory, then the first
// `depth` inline modules' names (`mod outer { mod inner { use self::x; } }` in a.rs reads a/outer/inner/).
inline std::string inlineModuleDir( const std::string& modDir, std::span<const std::string_view> inlineMods, std::size_t depth )
{
    std::string dir = modDir;
    for( std::size_t k = 0; k < depth && k < inlineMods.size(); ++k )
    {
        dir.append( dir.empty() ? "" : "/" ).append( inlineMods[ k ] );
    }
    return dir;
}

inline RustAnchor rustUseAnchor( std::string_view includerPath, std::span<const std::string_view> seg, const RustSite& site, const std::string& modDir )
{
    RustAnchor a;
    if( seg[0] == "crate" )
    {
        a.base        = std::string( site.crateRootDir );
        a.atCrateRoot = true;
        a.ok          = site.hasCrateRoot;   // no locatable crate root for this file → degrade
        return a;
    }
    if( seg[0] == "self" )
    {
        a.base   = inlineModuleDir( modDir, site.inlineMods, site.inlineMods.size() );   // the file's module, or the inline module around the directive
        a.inFile = !site.inlineMods.empty();
        a.ok     = true;
        return a;
    }
    if( seg[0] != "super" )
    {
        return a;   // `std::…` / external crate / bare → unresolved
    }
    const std::size_t      inlineDepth = site.inlineMods.size();
    const std::string_view dir         = includerDir( includerPath );
    const std::string_view name        = includerPath.substr( dir.empty() ? 0 : dir.size() + 1 );
    a.base                             = modDir;
    bool atRoot = site.isCrateRoot || name == "lib.rs" || name == "main.rs" || ( site.hasCrateRoot && a.base == site.crateRootDir );
    for( a.first = 0; a.first < seg.size() && seg[ a.first ] == "super"; ++a.first )
    {
        if( a.first < inlineDepth )
        {
            continue;   // still inside this file: an inline module's parent is the module around it
        }
        if( atRoot || a.base.empty() )
        {
            return a;
        }
        a.base = std::string( includerDir( a.base ) );
        atRoot = site.hasCrateRoot && a.base == site.crateRootDir;
    }
    if( a.first <= inlineDepth )   // every `super` stayed inside the file: the path after them is read from that module
    {
        a.base   = inlineModuleDir( modDir, site.inlineMods, inlineDepth - a.first );
        a.inFile = true;
        a.ok     = true;
        return a;
    }
    a.atCrateRoot = atRoot;
    a.ok          = true;
    return a;
}

// A Rust path split on `::` (`::a::b` reads as `a::b`; `a::` ends in an empty segment). Never empty.
inline std::vector<std::string_view> rustPathSegments( std::string_view path )
{
    std::vector<std::string_view> out;
    path.remove_prefix( path.starts_with( "::" ) ? 2 : 0 );
    for( std::size_t at = 0; at <= path.size(); )
    {
        const std::size_t end = std::min( path.find( "::", at ), path.size() );
        out.push_back( path.substr( at, end - at ) );
        at = end + 2;
    }
    return out;
}

// `mod x;` (body-less module-file declaration; `mod` the name after "mod:") → `x.rs` / `x/mod.rs` in the includer's MODULE directory
// (F2); the includer's own directory only when the module directory holds neither, which is where `#[path = "x.rs"] mod x;` points
// (the attribute is not captured; nushell lex.rs): without it that file could not be this module. Inside an inline `mod outer { }`
// it is the inline module's own directory, no #[path] tier (`mod outer { mod y; }` in a.rs is a/outer/y.rs).
inline std::uint32_t resolveRustModDecl( std::string_view includerPath, std::string_view modName, RustProbe& probe, const RustSite& site,
                                         const std::string& modDir )
{
    const std::string mod( modName );
    if( mod.empty() || mod.find( ':' ) != std::string::npos )
    {
        return kNoFile;
    }
    if( !site.inlineMods.empty() )
    {
        const std::string dir = inlineModuleDir( modDir, site.inlineMods, site.inlineMods.size() );
        probe( dir, mod + ".rs" );
        probe( dir, mod + "/mod.rs" );
        return probe.result();
    }
    for( const std::string_view dir : { std::string_view( modDir ), includerDir( includerPath ) } )
    {
        if( !probe.any() )
        {
            probe( dir, mod + ".rs" );
            probe( dir, mod + "/mod.rs" );
        }
    }
    return probe.result();
}

inline std::uint32_t resolveRustImport( std::string_view includerPath, std::string_view target,
                                        const HashMap<std::string, std::uint32_t>& fileIndex, const RustSite& site,
                                        const WsIncludeCtx* ws = nullptr, std::uint32_t includerFileId = kNoFile )
{
    if( target.empty() )
    {
        return kNoFile;
    }
    RustProbe         probe{ fileIndex, ws, includerFileId };
    const std::string modDir = rustModuleDir( includerPath, site.isCrateRoot );

    if( target.starts_with( "mod:" ) )
    {
        return resolveRustModDecl( includerPath, target.substr( 4 ), probe, site, modDir );
    }

    // `use …` — one path. A brace group never reaches here as one file (resolveRustUseTree flattens it first); an `as`
    // rename resolves the path it renames.
    if( target.find_first_of( "{}," ) != std::string_view::npos )
    {
        return kNoFile;
    }
    if( target.find_first_of( " \t\r\n" ) != std::string_view::npos )
    {
        std::vector<std::string> one;
        return flattenRustUseTree( target, std::string(), one ) && one.size() == 1
                 ? resolveRustImport( includerPath, one.front(), fileIndex, site, ws, includerFileId )
                 : kNoFile;
    }
    const std::vector<std::string_view> seg    = rustPathSegments( target );
    const RustAnchor                    anchor = rustUseAnchor( includerPath, seg, site, modDir );
    if( !anchor.ok )
    {
        return kNoFile;
    }
    // the segments after the anchor (a second anchor mid-path, `a::self`, `a::super`, is not read).
    const std::span<const std::string_view> path = std::span( seg ).subspan( anchor.first );
    if( path.empty() || std::ranges::any_of( path, []( std::string_view s ) { return s == "super" || s == "self" || s == "crate" || s.empty(); } ) )
    {
        return kNoFile;
    }
    const auto joinSegs = [ & ]( std::size_t upto )
    {
        std::string p;
        for( std::size_t k = 0; k < upto; ++k )
        {
            p.append( k ? "/" : "" ).append( path[k] );
        }
        return p;
    };

    // tier 1: the full path as a module file (`a/b.rs`, `a/b/mod.rs`) — unique-or-degrade, and it decides when anything hits.
    const std::string full = joinSegs( path.size() );
    probe( anchor.base, full + ".rs" );
    probe( anchor.base, full + "/mod.rs" );
    if( probe.any() )
    {
        return probe.result();
    }
    // tier 2: the parent module's file (`a.rs`, `a/mod.rs`: b an item of module a; for `super::x`, the parent's own file).
    if( path.size() >= 2 )
    {
        const std::string parent = joinSegs( path.size() - 1 );
        probe( anchor.base, parent + ".rs" );
        probe( anchor.base, parent + "/mod.rs" );
    }
    else if( seg[0] == "super" && !anchor.atCrateRoot && !anchor.inFile && !anchor.base.empty() )   // inFile: the parent module is this file (no edge)
    {
        const std::string_view up = includerDir( anchor.base );
        probe( up, std::string( std::string_view( anchor.base ).substr( up.empty() ? 0 : up.size() + 1 ) ) + ".rs" );
        probe( anchor.base, "mod.rs" );
    }
    return probe.result();
}

// The call narrow (forCallNarrow) does NOT read brace-group members: Rule 3 admits a member call's namesakes from every imported
// file by name, so a group's new file edges turned two declined calls into name-only edges (receiverevidencecheck callresult/rust
// use_try, ifacedispatchcheck n_rs_no_impl). The --deps / --arch / --impact file graph reads them; the narrow keeps the
// pre-RUST-ROOTS-A degrade for groups until Rule 3 stops pinning without receiver evidence (card RULE3-MEMBER-GUARD).
inline constexpr bool kCallNarrowReadsRustUseTrees = false;

// Every file a Rust `use` / `mod` directive resolves to, appended to `out` (distinct, in member order): a brace group
// resolves each member (resolveRustImport per leaf path), so `use crate::{a, b::C}` draws an edge to each module it names.
// A tree flattenRustUseTree cannot read draws nothing; `expandGroups=false` keeps a group unresolved (the call narrow's seam,
// kCallNarrowReadsRustUseTrees).
inline void resolveRustUseTree( std::string_view includerPath, std::string_view target, const HashMap<std::string, std::uint32_t>& fileIndex,
                                const RustSite& site, const WsIncludeCtx* ws, std::uint32_t includerFileId, std::vector<std::uint32_t>& out,
                                bool expandGroups = true )
{
    if( target.find( '{' ) == std::string_view::npos || !expandGroups )
    {
        if( const std::uint32_t f = resolveRustImport( includerPath, target, fileIndex, site, ws, includerFileId ); f != kNoFile )
        {
            out.push_back( f );
        }
        return;
    }
    std::vector<std::string> leaves;
    if( !flattenRustUseTree( target, std::string(), leaves ) )
    {
        return;
    }
    const std::size_t from = out.size();
    for( const std::string& leaf : leaves )
    {
        const std::uint32_t f = resolveRustImport( includerPath, leaf, fileIndex, site, ws, includerFileId );
        if( f != kNoFile && std::find( out.begin() + std::ptrdiff_t( from ), out.end(), f ) == out.end() )
        {
            out.push_back( f );
        }
    }
}

// ── Cross-root config-file import evidence (§3.2, decided 2026-07-11) ─────────────────────────────────
// tsconfig.json `compilerOptions.paths` aliases + go.mod `replace` directives that point at a SIBLING
// workspace root admit cross-root import resolution — the SAME evidence-only posture as includes
// (unique-or-degrade, never name-based). Config bytes are read (workspace-only, in canonical root order)
// by buildPreciseIncludeAdj; parsing is a PURE function of those bytes, so the merged graph stays
// deterministic (a warm==cold re-run reads identical config bytes ⇒ identical aliases ⇒ identical edges).
// On a single-root run NONE of this fires (buildPreciseIncludeAdj builds no WsIncludeCtx) — byte-identical.


// is `abs` inside (or equal to) `root`? Used to KEEP only aliases whose destination ESCAPES their own root
// (a cross-root alias) — an intra-root alias stays external exactly as a bare specifier is single-root.
inline bool pathIsUnder( std::string_view abs, std::string_view root ) noexcept
{
    if( abs == root )
    {
        return true;
    }
    return abs.size() > root.size() && abs.compare( 0, root.size(), root ) == 0 && abs[ root.size() ] == '/';
}

// trim ASCII whitespace from both ends of a view (no allocation).
inline std::string_view trimWs( std::string_view s ) noexcept
{
    while( !s.empty() && ( s.front() == ' ' || s.front() == '\t' || s.front() == '\r' ) )
    {
        s.remove_prefix( 1 );
    }
    while( !s.empty() && ( s.back() == ' ' || s.back() == '\t' || s.back() == '\r' ) )
    {
        s.remove_suffix( 1 );
    }
    return s;
}

// The first token of a go.mod directive operand — a module path or a directory — as the go.mod grammar spells it: bare
// (up to whitespace), an interpreted string ("example.com/x") or a raw string (`example.com/x`), the quotes removed. ""
// when the operand is empty or its quote never closes. Both go.mod readers (this file's replace aliases, graph.h's module
// census) read a path through it, so a quoted spelling names the same module as the bare one.
inline std::string_view goModToken( std::string_view s ) noexcept
{
    s = trimWs( s );
    if( s.empty() )
    {
        return {};
    }
    if( s.front() == '"' || s.front() == '`' )
    {
        const std::size_t close = s.find( s.front(), 1 );
        return close == std::string_view::npos ? std::string_view() : s.substr( 1, close - 1 );
    }
    return s.substr( 0, s.find_first_of( " \t" ) );
}

// Parse go.mod `replace OLD [ver] => NEW [ver]` directives (both single-line and grouped `replace ( … )`).
// A filesystem NEW target (`./…`, `../…`, or absolute) is resolved relative to the go.mod's root dir; when it
// ESCAPES `rootReal` (points at a sibling root) we mint a Go alias: module-path `OLD` → the on-disk dir.
// Registry/version targets (a bare module path on the RHS) are NOT filesystem replaces → ignored.
inline void parseGoModReplaces( const std::string& bytes, std::uint32_t fromRoot, const std::string& rootReal,
                                std::vector<ConfigAlias>& out )
{
    bool        inGroup = false;
    std::size_t i       = 0;
    while( i < bytes.size() )
    {
        std::size_t e = bytes.find( '\n', i );
        if( e == std::string::npos )
        {
            e = bytes.size();
        }
        std::string_view t = trimWs( std::string_view( bytes.data() + i, e - i ) );
        i = e + 1;
        if( t.empty() || t.substr( 0, 2 ) == "//" )
        {
            continue; // blank / comment
        }
        std::string_view body;
        if( inGroup )
        {
            if( t.front() == ')' ) { inGroup = false; continue; }
            body = t;
        }
        else if( t.substr( 0, 7 ) == "replace" )
        {
            std::string_view rest = trimWs( t.substr( 7 ) );
            if( rest.empty() )
            {
                continue;
            }
            if( rest.front() == '(' )
            {
                inGroup = true;
                rest = trimWs( rest.substr( 1 ) );
                if( rest.empty() )
                {
                    continue;
                }
            }
            body = rest;
        }
        else
        {
            continue;
        }

        const std::size_t arrow = body.find( "=>" );
        if( arrow == std::string_view::npos )
        {
            continue;
        }
        const std::string_view mod = goModToken( body.substr( 0, arrow ) );   // `"example.com/x" => "../x"` is x => ../x
        const std::string_view tgt = goModToken( body.substr( arrow + 2 ) );
        if( mod.empty() || tgt.empty() )
        {
            continue;
        }
        if( tgt.front() != '.' && tgt.front() != '/' )
        {
            continue; // not a filesystem replace → registry/version
        }
        std::string abs = ( tgt.front() == '/' ) ? std::string( tgt )
                                                  : lexicalNormalize( rootReal + "/" + std::string( tgt ) );
        if( abs.empty() || pathIsUnder( abs, rootReal ) )
        {
            continue; // must ESCAPE this root (cross-root only)
        }
        out.push_back( ConfigAlias{ fromRoot, std::string( mod ), std::move( abs ), true, true } );
    }
}

// Parse tsconfig.json `compilerOptions.paths` into aliases (a tolerant text scan — the coordinator-sanctioned
// line/text scanner, NOT a full JSON parser). Each `"alias/*": ["../dest/*"]` entry whose destination
// (resolved through `baseUrl`) ESCAPES `rootReal` mints a TS alias. A trailing `*` marks a wildcard (tail
// appended); the first array element is the destination. Only the FIRST tsconfig at the root is consulted.
inline void parseTsconfigPaths( const std::string& bytes, std::uint32_t fromRoot, const std::string& rootReal,
                                std::vector<ConfigAlias>& out )
{
    // read a JSON string whose opening quote is at bytes[q]; returns the (minimally-unescaped) content and
    // advances q past the closing quote.
    const auto readQuoted = [ & ]( std::size_t& q ) -> std::string
    {
        std::string s;
        ++q;                                                            // past the opening quote
        while( q < bytes.size() && bytes[ q ] != '"' )
        {
            if( bytes[ q ] == '\\' && q + 1 < bytes.size() ) { s.push_back( bytes[ q + 1 ] ); q += 2; continue; }
            s.push_back( bytes[ q ] );
            ++q;
        }
        if( q < bytes.size() )
        {
            ++q; // past the closing quote
        }
        return s;
    };

    // baseUrl (default "."), resolved to an absolute base the `paths` targets hang off.
    std::string baseUrl = ".";
    if( const std::size_t bp = bytes.find( "\"baseUrl\"" ); bp != std::string::npos )
    {
        if( const std::size_t c = bytes.find( ':', bp ); c != std::string::npos )
        {
            if( const std::size_t q = bytes.find( '"', c ); q != std::string::npos ) { std::size_t p = q; baseUrl = readQuoted( p ); }
        }
    }
    const std::string baseAbs = lexicalNormalize( rootReal + "/" + baseUrl );

    const std::size_t pp = bytes.find( "\"paths\"" );
    if( pp == std::string::npos )
    {
        return;
    }
    std::size_t p = bytes.find( '{', pp );
    if( p == std::string::npos )
    {
        return;
    }
    ++p;
    int depth = 1;
    while( p < bytes.size() && depth > 0 )
    {
        const char ch = bytes[ p ];
        if( ch == '{' )      { ++depth; ++p; continue; }
        if( ch == '}' )      { --depth; ++p; continue; }
        if( ch != '"' )      { ++p; continue; }

        std::size_t kp  = p;
        std::string key = readQuoted( kp );
        const std::size_t c = bytes.find( ':', kp );
        if( c == std::string::npos ) { p = kp; continue; }
        const std::size_t q = bytes.find( '"', c );                     // the first string in the value array
        if( q == std::string::npos ) { p = kp; continue; }
        std::size_t vp  = q;
        std::string val = readQuoted( vp );
        p = vp;

        bool wild = false;
        const auto stripStar = [ & ]( std::string& s ) { if( !s.empty() && s.back() == '*' ) { wild = true; s.pop_back(); } };
        stripStar( key );
        stripStar( val );
        if( key.empty() || val.empty() )
        {
            continue;
        }
        std::string abs = lexicalNormalize( baseAbs + "/" + val );
        while( !abs.empty() && abs.back() == '/' )
        {
            abs.pop_back();
        }
        if( abs.empty() || pathIsUnder( abs, rootReal ) )
        {
            continue; // cross-root only
        }
        out.push_back( ConfigAlias{ fromRoot, std::move( key ), std::move( abs ), wild, false } );
    }
}

// Resolve a Go `import "path"` to a concrete repo fileId via a go.mod `replace` alias (§3.2). Single-root /
// no-alias → kNoFile (DEFERRED, exactly as before). A matching alias maps the import path onto an on-disk
// PACKAGE directory in the destination root; the package resolves to a file only when that directory holds
// EXACTLY ONE `.go` file (unique-or-degrade — a package is a directory, so ≥2 files is honestly ambiguous).
inline std::uint32_t resolveGoImport( std::string_view target, const WsIncludeCtx* ws, std::uint32_t includerFileId )
{
    if( !ws || ws->configAliases.empty() || includerFileId == kNoFile || includerFileId >= ws->fileRoot->size() )
    {
        return kNoFile;
    }

    // the import path — the first quoted token (a single-line `import "x"`); grouped imports collapse to one
    // node upstream and are left unresolved (honest — no reliable per-spec split without a grammar change).
    std::string_view imp = target;
    if( const std::size_t q0 = imp.find( '"' ); q0 != std::string_view::npos )
    {
        const std::size_t q1 = imp.find( '"', q0 + 1 );
        if( q1 != std::string_view::npos )
        {
            imp = imp.substr( q0 + 1, q1 - q0 - 1 );
        }
        else
        {
            return kNoFile;
        }
    }
    if( imp.empty() )
    {
        return kNoFile;
    }

    const std::uint32_t incRoot = ( *ws->fileRoot )[ includerFileId ];
    std::uint32_t       hit     = kNoFile;
    const auto consider = [ & ]( std::uint32_t f )
    {
        if( f == kNoFile )
        {
            return;
        }
        if( hit == kNoFile )
        {
            hit = f;
        }
        else if( f != hit )
        {
            hit = kNoFile - 1; // second distinct file → ambiguous → degrade
        }
    };
    for( const ConfigAlias& al : ws->configAliases )
    {
        if( !al.isGo || al.fromRoot != incRoot )
        {
            continue;
        }
        std::string_view tail;
        if( imp == al.spec ) { /* the module root package */ }
        else if( imp.size() > al.spec.size() && imp.compare( 0, al.spec.size(), al.spec ) == 0 && imp[ al.spec.size() ] == '/' )
        {
            tail = imp.substr( al.spec.size() + 1 );
        }
        else
        {
            continue;
        }

        std::string dir = al.absDest;
        if( !tail.empty() ) { dir.push_back( '/' ); dir.append( tail ); }
        dir = lexicalNormalize( dir );
        if( dir.empty() )
        {
            continue;
        }

        // the single `.go` file DIRECTLY inside `dir` (a package = a directory). Counting distinct fileIds
        // is order-independent, so iterating the (unordered) absIndex still yields a deterministic result.
        const std::string prefix = dir + "/";
        for( const auto& [ apath, fid ] : ws->absIndex )
        {
            if( apath.size() <= prefix.size() || apath.compare( 0, prefix.size(), prefix ) != 0 )
            {
                continue;
            }
            if( apath.find( '/', prefix.size() ) != std::string::npos )
            {
                continue; // not a direct child (deeper package)
            }
            if( apath.size() < 3 || apath.compare( apath.size() - 3, 3, ".go" ) != 0 )
            {
                continue;
            }
            consider( fid );
        }
    }
    return ( hit == kNoFile || hit == kNoFile - 1 ) ? kNoFile : hit;
}

// ── Go module facts: go.mod module paths, local replaces, and each Go file's package import path ─────────────────────────
// Moved from graph.h (FE-A / FE-B) and receiverevidence.h for GO-IDENTITY: the include adjacency below reads the same package
// paths the false-edge rules and receiver evidence read, so one census serves all three.

// #999: which in-tree copy of a package a go.work selects. Two go.mod files may declare one module path (a stale copy, a clone
// beside a monorepo); the build of a module that a go.work `use`s takes the copy that go.work `use`s too, and takes it even over
// a replace in the importer's own go.mod (`go list` does). go.mod files are numbered in the order the census meets them.
struct GoWorkspaces
{
    std::vector<std::uint32_t>                       moduleOf;       // fileId → its go.mod (kNoFile: none)
    std::vector<std::uint32_t>                       workspaceOf;    // go.mod → the go.work nearest above it, when that uses it (kNoFile: none)
    std::vector<HashMap<std::string, std::uint32_t>> packageModule;  // go.work → import path → the used go.mod holding that package (kNoFile: two do)

    // the go.mod whose copy of package `path` the build of file `importer` takes; kNoFile when no go.work decides it
    std::uint32_t selected( std::uint32_t importer, std::string_view path ) const
    {
        const std::uint32_t module = importer < moduleOf.size() ? moduleOf[ importer ] : kNoFile;
        const std::uint32_t work   = module != kNoFile ? workspaceOf[ module ] : kNoFile;
        if( work == kNoFile )
        {
            return kNoFile;
        }
        const auto it = packageModule[ work ].find( std::string( path ) );
        return it == packageModule[ work ].end() ? kNoFile : it->second;
    }
    // is file `f`, whose package carries `path`, in a copy that the build of file `importer` does not take
    bool passesOver( std::uint32_t importer, std::uint32_t f, std::string_view path ) const
    {
        const std::uint32_t taken = selected( importer, path );
        return taken != kNoFile && moduleOf[ f ] != taken;
    }
};

// FE-B: each Go file's package import paths, built by goModuleCensus below — the nearest go.mod's module path plus the
// directory below it, and the path a LOCAL `replace L => ./D` gives a file under D (L plus the directory below D). A
// module-alias call proves a candidate by one of these paths EXACTLY. The directory-tail rule is left only for a candidate
// with no path when no in-tree file carries the import path either (a tree with no module facts for it at all).
struct GoPackagePaths
{
    std::vector<std::string>   nearest;    // fileId → "" when no go.mod with a module line sits at or above the file
    std::vector<std::string>   replaced;   // fileId → "" when no local replace maps the file's directory
    HashMap<std::string, char> known;      // every non-empty path in either table
    GoWorkspaces               workspaces; // #999: which copy answers when two go.mod files declare one module path

    // file `f`'s entry in `table` ("" when none)
    static std::string_view pathIn( const std::vector<std::string>& table, std::uint32_t f ) noexcept
    {
        return f < table.size() ? std::string_view( table[ f ] ) : std::string_view{};
    }
    bool hasPath( std::uint32_t f ) const noexcept
    {
        return !pathIn( nearest, f ).empty() || !pathIn( replaced, f ).empty();
    }
    // does `path` name file `f`'s package exactly
    bool names( std::uint32_t f, std::string_view path ) const noexcept
    {
        return !path.empty() && ( pathIn( nearest, f ) == path || pathIn( replaced, f ) == path );
    }
    // does `path`, imported by file `importer`, name file `f`'s package: as above, less a copy the importer's go.work passes over
    bool namesFor( std::uint32_t importer, std::uint32_t f, std::string_view path ) const
    {
        return names( f, path ) && !workspaces.passesOver( importer, f, path );
    }
    void note( std::vector<std::string>& table, std::uint32_t f, std::string path )
    {
        EXPECTS( f < table.size(), "goModuleCensus sizes both tables to ing.files" );
        if( !path.empty() )
        {
            known.try_emplace( path, '\0' );
        }
        table[ f ] = std::move( path );
    }
};

// The module path a go.mod declares (`module example.com/x`), or "" when the file has no module line.
inline std::string goModulePathOf( std::string_view text )
{
    std::size_t at = 0;
    while( at < text.size() )
    {
        std::size_t end = text.find( '\n', at );
        if( end == std::string_view::npos ) { end = text.size(); }
        std::string_view line = text.substr( at, end - at );
        at = end + 1;
        while( !line.empty() && ( line.front() == ' ' || line.front() == '\t' ) ) { line.remove_prefix( 1 ); }
        if( !line.starts_with( "module" ) || line.size() < 7 || ( line[ 6 ] != ' ' && line[ 6 ] != '\t' ) ) { continue; }
        line.remove_prefix( 7 );
        // The comment goes FIRST: `module x // c` and `module "x" // c` are x. goModToken (resolve.h) then reads the
        // path as the go.mod grammar spells it — bare, an interpreted string or a raw (backquoted) one — the reader the
        // replace lines below and resolve.h's replace aliases share, so the three spellings cannot drift apart.
        return std::string( goModToken( line.substr( 0, line.find( "//" ) ) ) );
    }
    return {};
}

// A go.mod's LOCAL replaces, as ( module path, directory as written ): every `replace X => ./local` (or ../, /) — a
// module replaced by a local directory is this tree's code under another path (a multi-root workspace's sibling root).
// Both the one-line form and the lines of a `replace ( … )` block; a version on either side is dropped.
inline std::vector<std::pair<std::string, std::string>> goLocalReplaces( std::string_view text )
{
    std::vector<std::pair<std::string, std::string>> out;
    for( std::size_t at = 0; at < text.size(); )
    {
        std::size_t end = text.find( '\n', at );
        end = end == std::string_view::npos ? text.size() : end;
        std::string_view line = text.substr( at, end - at );
        line = trimWs( line.substr( 0, line.find( "//" ) ) );   // a comment is no directive: `// a => ./b` names nothing
        at = end + 1;
        if( line.starts_with( "replace" ) )
        {
            line = trimWs( line.substr( 7 ) );
        }
        const std::size_t arrow = line.find( "=>" );
        if( arrow == std::string_view::npos || line.starts_with( "(" ) )
        {
            continue;
        }
        // either side may be quoted (`"X" => "./x"`, a raw `X`); goModToken also drops a version: `X v1.2.3 => ./x`
        const std::string_view left   = goModToken( line.substr( 0, arrow ) );
        const std::string_view target = goModToken( line.substr( arrow + 2 ) );
        if( !left.empty() && !target.empty() && ( target.front() == '.' || target.front() == '/' ) )
        {
            out.emplace_back( left, target );   // goModToken dropped the quotes and a version on each side
        }
    }
    return out;
}

// #999: go.work line `line` up to its `//` comment, its ends trimmed; a `//` inside a quoted directory is part of the directory.
// nullopt: a quote Go does not read (`'`, a backquote, one that never closes), and Go then refuses the whole file
inline std::optional<std::string_view> goWorkDirective( std::string_view line )
{
    bool quoted = false;
    for( std::size_t k = 0; k < line.size(); ++k )
    {
        quoted = quoted != ( line[ k ] == '"' );
        if( !quoted && ( line[ k ] == '\'' || line[ k ] == '`' ) )
        {
            return std::nullopt;
        }
        if( !quoted && line.substr( k ).starts_with( "//" ) )
        {
            return trimWs( line.substr( 0, k ) );
        }
    }
    return quoted ? std::nullopt : std::optional( trimWs( line ) );
}

// #999: the directory one go.work line uses, as written, its comment cut and its ends trimmed: `use ./dir`, or a line of a `use ( … )`
// block, which `inBlock` follows from line to line. "" for any other line.
inline std::string_view goWorkUseOf( std::string_view line, bool& inBlock )
{
    if( inBlock )
    {
        inBlock = !line.starts_with( ')' );
        return inBlock ? goModToken( line ) : std::string_view{};
    }
    if( !line.starts_with( "use" ) )
    {
        return {};
    }
    line.remove_prefix( 3 );
    inBlock = trimWs( line ) == "(";
    const bool oneLine = !inBlock && ( line.starts_with( ' ' ) || line.starts_with( '\t' ) );   // `used` is another word
    return oneLine ? goModToken( line ) : std::string_view{};
}

// The module paths a go.mod puts in the tree: its `module` line, and the left side of every local replace.
inline std::vector<std::string> goModuleTreePaths( std::string_view text )
{
    std::vector<std::string> paths;
    if( std::string m = goModulePathOf( text ); !m.empty() )
    {
        paths.push_back( std::move( m ) );
    }
    for( auto& [ module, dir ] : goLocalReplaces( text ) )
    {
        paths.push_back( std::move( module ) );
    }
    return paths;
}

// FE-B: root-relative directory `base` joined with a go.mod replace target `rel` (`./third/lib`, `../svc`); nullopt
// when the target is absolute or climbs above the root (no root-relative file can sit under it).
inline std::optional<std::string> goJoinRelDir( std::string_view base, std::string_view rel )
{
    if( rel.starts_with( '/' ) )
    {
        return std::nullopt;
    }
    std::vector<std::string_view> parts;
    for( std::string_view p : { base, rel } )
    {
        while( !p.empty() )
        {
            const std::size_t slash = p.find( '/' );
            const std::string_view seg = p.substr( 0, slash );
            p = slash == std::string_view::npos ? std::string_view{} : p.substr( slash + 1 );
            if( seg == ".." )
            {
                if( parts.empty() )
                {
                    return std::nullopt;
                }
                parts.pop_back();
            }
            else if( !seg.empty() && seg != "." )
            {
                parts.push_back( seg );
            }
        }
    }
    std::string joined;
    for( std::string_view p : parts )
    {
        joined.append( joined.empty() ? 0 : 1, '/' ).append( p );
    }
    return joined;
}

// FE-B: a Go package's import path — its go.mod's module path, then the package directory below the go.mod's directory
// (`example.com/qm` + `quoted/lib` under `quoted` → `example.com/qm/lib`); "" when the go.mod has no module line.
inline std::string goPackageImportPath( std::string_view modulePath, std::string_view modDir, std::string_view pkgDir )
{
    if( modulePath.empty() )
    {
        return {};
    }
    std::string_view below = pkgDir.substr( std::min( modDir.size(), pkgDir.size() ) );
    below.remove_prefix( below.starts_with( '/' ) ? 1 : 0 );
    std::string path( modulePath );
    if( !below.empty() )
    {
        path.append( 1, '/' ).append( below );
    }
    return path;
}

// The go.mod files goModuleCensus reads, once per disk directory: each one's tree paths (empty: no go.mod there), its
// own `module` line, and (FE-B) every local replace as ( root-relative replaced directory, module path ).
// GO-IDENTITY: one local replace of one go.mod: the module path it maps and the root-relative directory it names ("" with
// inTree false: the directory is outside the root, so this root holds none of the module's files)
struct GoReplace
{
    std::string module;
    std::string dir;
    bool        inTree = false;
};

struct GoModReads
{
    HashMap<std::string, std::vector<std::string>>   treePaths;
    HashMap<std::string, std::string>                moduleLine;
    HashMap<std::string, std::vector<GoReplace>>     replaces;   // GO-IDENTITY: per go.mod (disk directory), each local replace
    std::vector<std::pair<std::string, std::string>> replacedDirs;

    // the tree paths of the go.mod in disk directory `disk` (root-relative `modDir`), read on first use
    const std::vector<std::string>& read( const std::string& disk, std::string_view modDir )
    {
        auto [ it, fresh ] = treePaths.try_emplace( disk, std::vector<std::string>{} );
        if( fresh )
        {
            if( const std::optional<std::string> text = docparse::detail::readWholeFile( disk + "/go.mod" ) )
            {
                it->second = goModuleTreePaths( *text );
                moduleLine.try_emplace( disk, goModulePathOf( *text ) );
                for( auto& [ module, dir ] : goLocalReplaces( *text ) )
                {
                    std::optional<std::string> under = goJoinRelDir( modDir, dir );
                    replaces[ disk ].push_back( GoReplace{ module, under.value_or( std::string{} ), under.has_value() } );
                    if( under )
                    {
                        replacedDirs.emplace_back( std::move( *under ), std::move( module ) );
                    }
                }
            }
        }
        return it->second;
    }
};

// #999: disk directory `base` followed by the go.work path `written`, kept in base's spelling (the census's keys). nullopt: `written`
// is absolute, or climbs above the first directory of `base`
inline std::optional<std::string> goWorkDirAt( std::string base, std::string_view written )
{
    if( written.starts_with( '/' ) )
    {
        return std::nullopt;
    }
    for( const auto part : written | std::views::split( '/' ) )
    {
        const std::string_view seg( part.begin(), part.end() );
        if( seg.empty() || seg == "." )
        {
            continue;
        }
        if( seg != ".." )
        {
            base.append( 1, '/' ).append( seg );
            continue;
        }
        const std::size_t cut = base.rfind( '/' );
        if( cut == std::string::npos || std::string_view( base ).substr( cut + 1 ) == ".." )
        {
            return std::nullopt;
        }
        base.resize( cut );
    }
    return base;
}

// #999: the disk directories that go.work `text`, in disk directory `disk`, uses; none when Go refuses the file
inline HashSet<std::string> goWorkUsedDirs( std::string_view text, const std::string& disk )
{
    HashSet<std::string> used;
    bool                 inBlock = false;
    for( std::size_t at = 0; at < text.size(); )
    {
        const std::size_t                     end       = std::min( text.find( '\n', at ), text.size() );
        const std::optional<std::string_view> directive = goWorkDirective( text.substr( at, end - at ) );
        if( !directive )
        {
            return {};
        }
        const std::string_view written = goWorkUseOf( *directive, inBlock );
        at = end + 1;
        if( std::optional<std::string> dir = written.empty() ? std::nullopt : goWorkDirAt( disk, written ) )
        {
            used.insert( std::move( *dir ) );
        }
    }
    return used;
}

// #999: the go.mod files the census met, numbered, and the go.work files found above them, each read once. Directories are spelled
// as on disk: two workspace roots may hold one root-relative path.
struct GoWorkReads
{
    HashMap<std::string, std::uint32_t> moduleAt;   // go.mod directory → its number
    std::vector<std::string>            declared;   // go.mod → the module path its `module` line declares
    HashMap<std::string, std::uint32_t> workAt;     // directory → its go.work's number (kNoFile: it holds none)
    std::vector<HashSet<std::string>>   usedDirs;   // go.work → the directories it uses

    // the go.work in directory `disk`, read on first use
    std::uint32_t workIn( const std::string& disk )
    {
        const auto [ it, fresh ] = workAt.try_emplace( disk, kNoFile );
        const std::optional<std::string> text = fresh ? docparse::detail::readWholeFile( disk + "/go.work" ) : std::nullopt;
        if( text )
        {
            it->second = std::uint32_t( usedDirs.size() );
            usedDirs.push_back( goWorkUsedDirs( *text, disk ) );
        }
        return it->second;
    }

    // the go.work that governs a build in directory `moduleDisk` (`dir` below its root): the nearest one at or above it inside the
    // root, and only when it uses that directory (Go refuses to build a module its go.work leaves out). kNoFile: none
    std::uint32_t workspaceFor( const std::string& moduleDisk, std::string_view dir )
    {
        std::string disk = moduleDisk;
        while( true )
        {
            if( const std::uint32_t work = workIn( disk ); work != kNoFile )
            {
                return usedDirs[ work ].contains( moduleDisk ) ? work : kNoFile;
            }
            const std::size_t diskCut = disk.rfind( '/' );
            if( dir.empty() || diskCut == std::string::npos )
            {
                return kNoFile;
            }
            disk.resize( diskCut );
            const std::size_t cut = dir.rfind( '/' );
            dir = dir.substr( 0, cut == std::string_view::npos ? 0 : cut );
        }
    }

    // file `f`'s go.mod, which declares `path`, sits in directory `disk` (root-relative `modDir`): the file gets its number, and a new
    // go.mod its workspace
    void noteModule( const IngestResult& ing, GoWorkspaces& out, std::uint32_t f, const std::string& disk, std::string_view modDir, const std::string& path )
    {
        std::uint32_t& module = moduleAt.try_emplace( disk, kNoFile ).first->second;
        if( module == kNoFile )
        {
            module = std::uint32_t( out.workspaceOf.size() );
            declared.push_back( path );
            // a workspace of several roots leads modDir with the root's label, which is no directory
            out.workspaceOf.push_back( workspaceFor( disk, ing.fileRoot.empty() ? modDir : stripRootLabel( modDir, ing.rootLabels[ ing.fileRoot[ f ] ] ) ) );
        }
        out.moduleOf.resize( f, kNoFile );   // the files before it that sit under no go.mod
        out.moduleOf.push_back( module );
    }

    // go.mod → the go.work files that use it, less one that uses two go.mod files of one module path: Go refuses that go.work
    std::vector<std::vector<std::uint32_t>> worksUsing() const
    {
        std::vector<std::vector<std::uint32_t>> works( moduleAt.size() );
        for( std::uint32_t work = 0; work < std::uint32_t( usedDirs.size() ); ++work )
        {
            std::vector<std::uint32_t> used;
            HashSet<std::string_view>  paths;
            for( const std::string& dir : usedDirs[ work ] )
            {
                if( const auto module = moduleAt.find( dir ); module != moduleAt.end() )
                {
                    used.push_back( module->second );
                    paths.insert( declared[ module->second ] );
                }
            }
            for( const std::uint32_t module : used | std::views::take( paths.size() == used.size() ? used.size() : 0 ) )
            {
                works[ module ].push_back( work );
            }
        }
        return works;
    }
};

// The Go module census of one ingest (goModuleCensus below): every in-tree go.mod's module path (sorted), which files sit
// under a go.mod inside the root, and each Go file's package import paths.
struct GoModuleCensus
{
    std::vector<std::string>              modules;
    std::vector<char>                     underModule;
    GoPackagePaths                        packages;
    std::vector<std::vector<GoReplace>>   replaceSets;    // GO-IDENTITY: one go.mod's local replaces, ( module path, directory ) each
    std::vector<std::uint32_t>            replaceSetOf;   // fileId → its go.mod's replaceSets entry (kNoFile: none)

    // the local replace in file `f`'s OWN go.mod that maps import path `path` (the replaced module or a package below it; the
    // longest module path when two nest), or null. Each go.mod's replaces are its own: another module's replace of the same
    // path never answers for this file (CR #1023: the dirs were pooled across modules).
    const GoReplace* replaceFor( std::uint32_t f, std::string_view path ) const
    {
        const std::uint32_t set = f < replaceSetOf.size() ? replaceSetOf[ f ] : kNoFile;
        const GoReplace*    best = nullptr;
        const std::span<const GoReplace> replaces = set != kNoFile ? std::span<const GoReplace>( replaceSets[ set ] ) : std::span<const GoReplace>{};
        for( const GoReplace& r : replaces )
        {
            if( pathIsUnder( path, r.module ) && ( best == nullptr || r.module.size() > best->module.size() ) )
            {
                best = &r;
            }
        }
        // two replaces of that module to different places (`lib v1.0.0 => ./old`, `lib v1.1.0 => ./new`: the version is dropped, so
        // which one the build selects is not read): the module is replaced, by neither directory this reads (CR #1030)
        static const GoReplace kConflicting{};
        const bool conflicting = best != nullptr && std::ranges::any_of( replaces, [ & ]( const GoReplace& r )
        {
            return r.module == best->module && ( r.dir != best->dir || r.inTree != best->inTree );
        } );
        return conflicting ? &kConflicting : best;
    }
};

// FE-B: record `fileId`'s package import path, its go.mod found in disk directory `disk` (root-relative `modDir`)
inline void noteGoPackagePath( const IngestResult& ing, GoModuleCensus& census, const GoModReads& reads, const std::string& disk,
                               std::uint32_t fileId, std::string_view modDir )
{
    if( const auto ml = reads.moduleLine.find( disk ); ml != reads.moduleLine.end() )
    {
        census.packages.note( census.packages.nearest, fileId, goPackageImportPath( ml->second, modDir, includerDir( rootRelPath( ing, fileId ) ) ) );
    }
}

// FE-B: every Go file under a locally replaced directory (the deepest one when replaces nest) gets the replaced module's
// path plus the directory below it — `replace github.com/up/lib => ./third/lib` makes third/lib/x.go `github.com/up/lib`
inline void noteGoReplacedPaths( const IngestResult& ing, GoModuleCensus& census, const std::vector<char>& isGoFile,
                                 const std::vector<std::pair<std::string, std::string>>& replacedDirs )
{
    for( std::uint32_t f = 0; f < isGoFile.size() && !replacedDirs.empty(); ++f )
    {
        if( isGoFile[ f ] == 0 )
        {
            continue;
        }
        const std::string_view pkgDir = includerDir( rootRelPath( ing, f ) );
        const std::pair<std::string, std::string>* best = nullptr;
        for( const auto& rd : replacedDirs )
        {
            if( ( rd.first.empty() || pathIsUnder( pkgDir, rd.first ) ) && ( best == nullptr || rd.first.size() > best->first.size() ) )
            {
                best = &rd;
            }
        }
        if( best != nullptr )
        {
            census.packages.note( census.packages.replaced, f, goPackageImportPath( best->second, best->first, pkgDir ) );
        }
    }
}

// GO-IDENTITY: file `fileId`'s go.mod (in disk directory `disk`) maps the module paths its local replaces name; one
// replaceSets entry per go.mod (`setAt`: disk directory → entry)
inline void noteGoReplaceSet( GoModuleCensus& census, const GoModReads& reads, HashMap<std::string, std::uint32_t>& setAt, const std::string& disk,
                              std::uint32_t fileId )
{
    const auto own = reads.replaces.find( disk );
    if( own == reads.replaces.end() )
    {
        return;
    }
    const auto [ at, fresh ] = setAt.try_emplace( disk, std::uint32_t( census.replaceSets.size() ) );
    if( fresh )
    {
        census.replaceSets.push_back( own->second );
    }
    census.replaceSetOf[ fileId ] = at->second;
}

// #999: per go.work, the module that holds each package of the modules it uses. A `_test.go` file makes no importable package
inline void noteGoWorkspacePackages( const IngestResult& ing, GoPackagePaths& packages, const GoWorkReads& reads )
{
    GoWorkspaces& out = packages.workspaces;
    out.moduleOf.resize( ing.files.size(), kNoFile );
    out.packageModule.resize( reads.usedDirs.size() );
    const std::vector<std::vector<std::uint32_t>> worksUsing = reads.worksUsing();
    for( std::uint32_t f = 0; f < std::uint32_t( ing.files.size() ) && !reads.usedDirs.empty(); ++f )
    {
        const std::string&  path   = packages.nearest[ f ];
        const std::uint32_t module = out.moduleOf[ f ];
        if( path.empty() || rootRelPath( ing, f ).ends_with( "_test.go" ) )
        {
            continue;
        }
        for( const std::uint32_t work : worksUsing[ module ] )
        {
            const auto [ it, fresh ] = out.packageModule[ work ].try_emplace( path, module );
            it->second = fresh || it->second == module ? module : kNoFile;   // two used modules hold it: Go refuses that go.work
        }
    }
}

// FE-A's Go module census: for every Go file (by its .go name, so a doc.go of only `package x` and its comment counts too),
// the go.mod at or above its directory INSIDE the root (read once per directory); every module path found joins `modules`.
// A file with none above it is unknown (underModule 0). graph.h's false-edge rules keep it (collectGoModules), and
// GO-IDENTITY's package import edges read its package paths.
inline GoModuleCensus goModuleCensus( const IngestResult& ing )
{
    GoModuleCensus census;
    census.underModule.assign( ing.files.size(), 0 );
    census.packages.nearest.assign( ing.files.size(), std::string{} );
    census.packages.replaced.assign( ing.files.size(), std::string{} );
    census.replaceSetOf.assign( ing.files.size(), kNoFile );
    GoModReads                          reads;
    GoWorkReads                         works;
    HashMap<std::string, char>          seenModule;
    HashMap<std::string, std::uint32_t> replaceSetAt;   // go.mod disk directory → its replaceSets entry
    std::vector<char>          isGoFile( ing.files.size(), 0 );
    for( std::uint32_t f = 0; f < std::uint32_t( ing.files.size() ); ++f )
    {
        std::string_view rel = rootRelPath( ing, f );
        if( includeLangOf( rel ) != IncludeLang::Go )
        {
            continue;
        }
        isGoFile[ f ] = 1;
        std::string disk = diskPath( ing, f );
        // walk up as many directories as the root-relative path has, never above the root
        while( true )
        {
            const std::size_t relCut  = rel.rfind( '/' );
            const std::size_t diskCut = disk.rfind( '/' );
            if( diskCut == std::string::npos )
            {
                break;
            }
            disk.resize( diskCut );
            const std::string_view          modDir = relCut == std::string_view::npos ? std::string_view{} : rel.substr( 0, relCut );
            const std::vector<std::string>& paths  = reads.read( disk, modDir );
            if( !paths.empty() )
            {
                census.underModule[ f ] = 1;
                noteGoPackagePath( ing, census, reads, disk, f, modDir );
                noteGoReplaceSet( census, reads, replaceSetAt, disk, f );
                works.noteModule( ing, census.packages.workspaces, f, disk, modDir, reads.moduleLine[ disk ] );
                for( const std::string& m : paths )
                {
                    if( seenModule.try_emplace( m, '\0' ).second )
                    {
                        census.modules.push_back( m );
                    }
                }
                break;
            }
            if( relCut == std::string_view::npos )
            {
                break;   // the root itself was the last directory read
            }
            rel = modDir;
        }
    }
    std::sort( census.modules.begin(), census.modules.end() );         // determinism: discovery order follows file order
    std::sort( reads.replacedDirs.begin(), reads.replacedDirs.end() );   // ... and so would a tie between two replaces of one dir
    noteGoReplacedPaths( ing, census, isGoFile, reads.replacedDirs );
    noteGoWorkspacePackages( ing, census.packages, works );
    return census;
}

// One in-tree Go package: the directory its files sit in, its non-test files in id order, and whether a second directory
// carries the same import path (then the path names no one package)
struct GoPackage
{
    std::string_view           dir;
    std::vector<std::uint32_t> files;
    bool                       twoDirs = false;
};

// import path → its package, over every non-test Go file the census gave a path (the views point into `census`): its nearest
// go.mod's path only. A local replace's path is not pooled here: it answers only for an importer whose OWN go.mod writes the
// replace (GoModuleCensus::replaceFor, CR #1023)
inline std::pair<std::vector<GoPackage>, HashMap<std::string_view, std::uint32_t>> goPackageIndex( const IngestResult& ing, const GoModuleCensus& census )
{
    std::vector<GoPackage>                   packages;
    HashMap<std::string_view, std::uint32_t> packageOf;
    for( std::uint32_t f = 0; f < std::uint32_t( ing.files.size() ); ++f )
    {
        const std::string_view rel = rootRelPath( ing, f );
        for( const std::string_view path : { GoPackagePaths::pathIn( census.packages.nearest, f ) } )
        {
            if( path.empty() || rel.ends_with( "_test.go" ) )
            {
                continue;
            }
            const auto [ it, fresh ] = packageOf.try_emplace( path, std::uint32_t( packages.size() ) );
            if( fresh )
            {
                packages.push_back( GoPackage{ includerDir( rel ), {}, false } );
            }
            GoPackage& p = packages[ it->second ];
            p.twoDirs = p.twoDirs || p.dir != includerDir( rel );
            if( p.files.empty() || p.files.back() != f )
            {
                p.files.push_back( f );
            }
        }
    }
    return { std::move( packages ), std::move( packageOf ) };
}

// GO-IDENTITY: root-relative directory → the non-test Go files directly in it, in id order (the views point into `ing`)
inline HashMap<std::string_view, std::vector<std::uint32_t>> goPackagesByDir( const IngestResult& ing )
{
    HashMap<std::string_view, std::vector<std::uint32_t>> byDir;
    for( std::uint32_t f = 0; f < std::uint32_t( ing.files.size() ); ++f )
    {
        const std::string_view rel = rootRelPath( ing, f );
        if( includeLangOf( rel ) == IncludeLang::Go && !rel.ends_with( "_test.go" ) )
        {
            byDir[ includerDir( rel ) ].push_back( f );
        }
    }
    return byDir;
}

// The files of import path `path`, which the importer's own go.mod maps through replace `r`: the package in r's directory plus
// the part of `path` below r's module. None when r names a directory outside the root (a sibling root's is resolveGoImport's).
inline std::span<const std::uint32_t> replacedPackageFiles( const GoReplace& r, std::string_view path, const HashMap<std::string_view, std::vector<std::uint32_t>>& byDir )
{
    if( !r.inTree )
    {
        return {};
    }
    std::string_view below = path.substr( r.module.size() );
    below.remove_prefix( below.starts_with( '/' ) ? 1 : 0 );
    std::string dir = r.dir;
    if( !below.empty() )
    {
        dir.append( dir.empty() ? 0 : 1, '/' ).append( below );
    }
    const auto it = byDir.find( std::string_view( dir ) );
    return it == byDir.end() ? std::span<const std::uint32_t>{} : std::span<const std::uint32_t>( it->second );
}

// #999: `to` is the file that `inc`, a Go import, reaches through a replace into a sibling root (resolveGoImport); kNoFile when the
// importer's go.work takes another copy of the package. `census` is read on the first such import: few trees hold one.
inline std::uint32_t goReplaceTarget( const IngestResult& ing, std::optional<GoModuleCensus>& census, const Include& inc, std::uint32_t to )
{
    if( !census )
    {
        census = goModuleCensus( ing );
    }
    const std::string_view clause = inc.target;
    const std::size_t      quote  = clause.find( '"' );
    const std::string_view path   = goModToken( clause.substr( quote == std::string_view::npos ? 0 : quote ) );
    return census->packages.workspaces.passesOver( inc.fileId, to, path ) ? kNoFile : to;
}

// GO-IDENTITY G0: a Go import spec names a PACKAGE — the non-test `.go` files of ONE directory — by its import path, which
// goModuleCensus gives every Go file (the nearest go.mod's module path plus the directory below it, or a local replace's
// path). Each spec a file writes (its ModuleAlias binding: aliased, dot and plain alike; a blank `_` import binds nothing
// and draws nothing) draws an edge to every file of the package that path names, when exactly ONE in-tree directory
// carries the path (two directories: no edge, never a guess, unless the importer's go.work uses exactly one of the two: that
// one, #999). A path no in-tree package carries (`fmt`,
// `k8s.io/api/core/v1`, an in-module path whose directory holds no Go file) draws none. A path a local replace in the
// importer's own go.mod maps is that replace's: only the directory it names in the tree answers (a sibling root's is
// resolveGoImport's, a missing one draws nothing), never a namesake module's. A `_test.go` file is never one of a
// package's importable files. A pair already drawn (resolveGoImport's sibling-root replace, a second spec of one package)
// is not drawn again. Package granularity is the honest grain: which file of the package declares the name the importer
// uses is a symbol question, which the call graph answers.
inline void appendGoPackageEdges( const IngestResult& ing, std::vector<std::uint32_t>& edgeFrom, std::vector<std::uint32_t>& edgeTo )
{
    const auto goSpec = [ & ]( const Binding& b )
    {
        return b.kind == LocalBindKind::ModuleAlias && !b.isFromAssignment && b.fileId < ing.files.size() && !b.typeName.empty()
            && includeLangOf( rootRelPath( ing, b.fileId ) ) == IncludeLang::Go;
    };
    if( std::ranges::none_of( ing.bindings, goSpec ) )
    {
        return;   // no Go import spec: no go.mod is read
    }
    const GoModuleCensus census                    = goModuleCensus( ing );
    const auto [ packages, packageOf ]             = goPackageIndex( ing, census );
    const HashMap<std::string_view, std::vector<std::uint32_t>> packageInDir = goPackagesByDir( ing );
    HashSet<std::uint64_t>                       drawn;
    for( std::size_t k = 0; k < edgeFrom.size(); ++k )
    {
        drawn.insert( hashutil::packPair( edgeFrom[ k ], edgeTo[ k ] ) );
    }
    // the files that carry `path` for file `importer`: the package its own go.mod's local replace names, else the one package of that path,
    // or both copies of it where its go.work takes one of the two (#999: before a replace; passesOver then drops the other)
    const auto importedFiles = [ & ]( std::uint32_t importer, std::string_view path ) -> std::span<const std::uint32_t>
    {
        const bool       used  = census.packages.workspaces.selected( importer, path ) != kNoFile;
        const GoReplace* local = used ? nullptr : census.replaceFor( importer, path );
        const auto       it    = packageOf.find( path );
        if( local != nullptr )
        {
            return replacedPackageFiles( *local, path, packageInDir );
        }
        return it != packageOf.end() && ( used || !packages[ it->second ].twoDirs ) ? std::span<const std::uint32_t>( packages[ it->second ].files )
                                                                                    : std::span<const std::uint32_t>{};
    };
    for( const Binding& b : ing.bindings | std::views::filter( goSpec ) )
    {
        const std::string_view path  = b.typeName;
        const auto             draws = [ & ]( std::uint32_t t )
        {
            return t != b.fileId && !census.packages.workspaces.passesOver( b.fileId, t, path ) && drawn.insert( hashutil::packPair( b.fileId, t ) ).second;
        };
        for( const std::uint32_t to : importedFiles( b.fileId, path ) | std::views::filter( draws ) )
        {
            edgeFrom.push_back( b.fileId );
            edgeTo.push_back( to );
        }
    }
}

// ─── kParserVer 81 Step-As: Bash / Ruby / Lua / Elixir ───────────────────────────────────────────────
//
// One shared shape, the same one Python and TS already use: build a small FIXED list of candidate
// relative paths, probe each through joinNormalizeLookup, and resolve IFF exactly ONE distinct fileId
// comes back. Two or more ⇒ kNoFile (degrade, no guess); zero ⇒ kNoFile. Nothing here ever falls back to
// a basename or a path SUFFIX match, which is the one shortcut that would make all four of these look
// far better on a benchmark and be wrong in a way no user could see.

// The unique-or-degrade accumulator every Step-A below shares — `hit` holds the single fileId found so
// far, `kNoFile - 1` is the "a second, different file also answered" tombstone (≠ any real id), and the
// caller reads the result through `result()`.
struct UniqueProbe
{
    std::uint32_t hit = kNoFile;

    void consider( std::uint32_t f ) noexcept
    {
        if( f == kNoFile )      { return; }
        if( hit == kNoFile )    { hit = f; }
        else if( f != hit )     { hit = kNoFile - 1; }
    }
    [[nodiscard]] std::uint32_t result() const noexcept { return ( hit == kNoFile || hit == kNoFile - 1 ) ? kNoFile : hit; }
};

// Probe `rel` against the includer's own directory AND every ANCESTOR of it, unique-or-degrade.
//
// This is the answer to "the anchor is not knowable, so which base do I join against?" — the question a
// `. "$ROOT/scripts/x.sh"`, a Lua `require "pkg.mod"` and a Ruby load-path `require "lib/x"` all ask, and
// the three earlier Step-As (Python/TS/Rust) never had to, because their anchors are stated in the
// specifier. The first implementation of this probed the includer's dir plus an EMPTY base, on the
// reasoning that an empty base is "the crawl root". IT IS NOT, and the bug that exposed it is worth
// recording: `ing.files` carry the crawl root exactly as it was WRITTEN on the command line, so
// `ripwire .` stores `test/foo.sh` (empty base == the root, probe works) while `ripwire /abs/repo` stores
// `/abs/repo/test/foo.sh` (empty base matches nothing, probe silently inert). Measured on this repo:
// `ripwire .` resolved 26 of 29 `source` directives and `ripwire "$PWD"` resolved 13 — the SAME tree,
// the same files, a different spelling of the root. An MCP server always passes an absolute path, so the
// inert half would have been the half real users got.
//
// Walking ancestors fixes it without adding a crawl-root parameter and without moving any other language:
// the ancestor chain of an absolute includer reaches the absolute crawl root, the chain of a relative one
// reaches the empty base, and in both cases it stops finding matches exactly at the root because no
// fileIndex key lives above it. It is also the more honest rule on its own terms — an unknown `$VAR` is
// SOME directory, and the directories there is evidence for are the ones the file actually sits under.
// The depth cap is a hostile-input bound (a path cannot have 64 meaningful ancestors); exceeding it
// simply stops probing, which can only lose an edge, never invent one.
inline void probeUpward( std::string_view baseDir, std::string_view rel, UniqueProbe& p,
                         const HashMap<std::string, std::uint32_t>& fileIndex,
                         const WsIncludeCtx* ws, std::uint32_t includerFileId )
{
    std::string_view dir = baseDir;
    for( int guard = 0; guard < 64; ++guard )
    {
        p.consider( joinNormalizeLookup( dir, rel, fileIndex, ws, includerFileId ) );
        if( dir.empty() )
        {
            return;
        }
        const std::size_t slash = dir.rfind( '/' );
        dir = ( slash == std::string_view::npos ) ? std::string_view{} : dir.substr( 0, slash );
    }
}

// How far into `spec` the shell expansion that starts at `spec[i]` runs, or i when nothing starts there.
// Handles `$(cmd)` (paren-balanced, so `$(dirname "$0")` closes correctly), backtick substitution,
// `${VAR…}` (brace-balanced), and a bare `$NAME` / `$1` / `$@`. Pure, bounds-checked, no allocation.
inline std::size_t shellExpansionEnd( std::string_view spec, std::size_t i ) noexcept
{
    if( i >= spec.size() )
    {
        return i;
    }
    if( spec[i] == '`' )
    {
        const std::size_t close = spec.find( '`', i + 1 );
        return ( close == std::string_view::npos ) ? spec.size() : close + 1;
    }
    if( spec[i] != '$' || i + 1 >= spec.size() )
    {
        return i;
    }
    const char c = spec[ i + 1 ];
    if( c == '(' || c == '{' )
    {
        const char open = c, close = ( c == '(' ) ? ')' : '}';
        int depth = 0;
        for( std::size_t k = i + 1; k < spec.size(); ++k )
        {
            if( spec[k] == open )       { ++depth; }
            else if( spec[k] == close ) { if( --depth == 0 ) { return k + 1; } }
        }
        return spec.size();   // unterminated → the whole rest is expansion, so no literal tail survives
    }
    std::size_t k = i + 1;
    if( ( c >= 'A' && c <= 'Z' ) || ( c >= 'a' && c <= 'z' ) || c == '_' )
    {
        while( k < spec.size() && ( ( spec[k] >= 'A' && spec[k] <= 'Z' ) || ( spec[k] >= 'a' && spec[k] <= 'z' )
                                    || ( spec[k] >= '0' && spec[k] <= '9' ) || spec[k] == '_' ) )
        {
            ++k;
        }
        return k;
    }
    return k + 1;   // `$1`, `$@`, `$*`, `$?`, `$$` — one character
}

// ── Bash Step-A — SOUND, with an explicitly FLOORED case. `source FILE` / `. FILE`.
// The specifier is a written path, so there is no name→path convention at all; the whole difficulty is
// that the path is usually built out of a variable (`. "$ROOT/scripts/cxxstd.sh"` — 29 of 29 source lines
// in this repo's own test/ take that shape, so the expansion case IS the ordinary case).
//
// The rule: reduce the specifier to the LITERAL TAIL after its last expansion. If that tail begins with
// `/`, everything variable is confined to the DIRECTORY part and the remainder is a real relative path —
// probe it, both relative-to-includer and relative-to-crawl-root, unique-or-degrade. If it does not
// (`"$1"`, `"$dir/$name.sh"`, `"${p}.sh"`), the FILENAME itself is variable and nothing is knowable:
// return kNoFile. That is a FLOOR, not a zero — the directive is still captured and still shows in
// `--deps` as `<inc t="$1"/>` with no edge, the same disclosure an unresolvable `#include <vector>` gets.
// An absolute or `~`-rooted literal is outside the crawl by construction and also floors.
//
// Probing root-relative for a variable-anchored path is the same move Python's ABSOLUTE-import probe
// makes, and it is what makes `$ROOT/scripts/cxxstd.sh` land on `scripts/cxxstd.sh`: `$ROOT` is unknown,
// but the crawl root is the only anchor in evidence and unique-or-degrade catches it being the wrong one.
inline std::uint32_t resolveBashSource( std::string_view includerPath, std::string_view target,
                                        const HashMap<std::string, std::uint32_t>& fileIndex,
                                        const WsIncludeCtx* ws = nullptr, std::uint32_t includerFileId = kNoFile )
{
    if( target.empty() || target.front() == '~' )
    {
        return kNoFile;
    }
    std::size_t lastEnd = 0;
    for( std::size_t i = 0; i < target.size(); )
    {
        const std::size_t e = shellExpansionEnd( target, i );
        if( e > i ) { lastEnd = e;  i = e; }
        else        { ++i; }
    }
    std::string_view rel        = target;
    const bool       anchorKnown = ( lastEnd == 0 );
    if( !anchorKnown )
    {
        rel = target.substr( lastEnd );
        if( rel.empty() || rel.front() != '/' )
        {
            return kNoFile;   // the FILENAME is variable — floored, disclosed at the site
        }
        rel.remove_prefix( 1 );
    }
    if( rel.empty() || rel.front() == '/' )
    {
        return kNoFile;       // absolute literal → outside the crawl
    }

    UniqueProbe p;
    if( anchorKnown && rel.front() == '.' )
    {
        // `./x.sh` / `../x.sh` — the anchor IS stated, relative to the sourcing file. One probe, no walk.
        p.consider( joinNormalizeLookup( includerDir( includerPath ), rel, fileIndex, ws, includerFileId ) );
        return p.result();
    }
    probeUpward( includerDir( includerPath ), rel, p, fileIndex, ws, includerFileId );
    return p.result();
}

// ── Lua Step-A — SOUND. `require "a.b"` → package.path's dotted convention: dots become directory
// separators and the module is either `a/b.lua` or the package form `a/b/init.lua`. Probed relative to
// the requiring file AND against a small fixed list of source roots — "" (the crawl root), `src/` and
// `lua/`, the last because a Neovim plugin's `require("plug.mod")` lives at `lua/plug/mod.lua` and that
// is a large fraction of the Lua in the world. Unique-or-degrade across every probe, so a tree that
// answers one specifier from two roots resolves to NEITHER rather than to whichever was probed first.
// A specifier that names nothing in the tree (`require "socket"`, a C rock) is simply unresolved: no
// edge, and the directive is still visible in `--deps` as its own `<inc t="socket"/>` row.
inline std::uint32_t resolveLuaRequire( std::string_view includerPath, std::string_view target,
                                        const HashMap<std::string, std::uint32_t>& fileIndex,
                                        const WsIncludeCtx* ws = nullptr, std::uint32_t includerFileId = kNoFile )
{
    if( target.empty() )
    {
        return kNoFile;
    }
    std::string modPath;
    modPath.reserve( target.size() );
    for( const char c : target )
    {
        modPath.push_back( c == '.' ? '/' : c );
    }
    if( modPath.empty() || modPath.front() == '/' )
    {
        return kNoFile;
    }
    const std::string cand[ 2 ] = { modPath + ".lua", modPath + "/init.lua" };
    static constexpr std::string_view kRoots[] = { "", "src/", "lua/" };

    UniqueProbe p;
    const std::string_view dir = includerDir( includerPath );
    for( const std::string& c : cand )
    {
        for( const std::string_view r : kRoots )
        {
            probeUpward( dir, std::string( r ) + c, p, fileIndex, ws, includerFileId );
        }
    }
    return p.result();
}

// ── Dart Step-A — SOUND (#551). A Dart import or export names ONE file by its URI, and this tool can evaluate two of its forms
// without a build system:
//   * a RELATIVE URI (`'a/b.dart'`, `'../c.dart'`): joined to the importing file's directory with `.`/`..` collapsed, one exact
//     probe. No upward walk and no fallback: `import 'b.dart';` in lib/x/c.dart names lib/x/b.dart and nothing else.
//   * `package:NAME/PATH`: `<directory of the pubspec.yaml whose name: is NAME>/lib/PATH`, refused when PATH has a `..` segment (it
//     could climb out of lib/). The NAME decides, never where the importer
//     sits: two packages in one tree each answer for their own name. A name two pubspec.yaml files declare resolves only through the
//     one whose directory holds the importer (a nested example app beside its package), else not at all. `packages` is the census
//     (buildDartPackages); a caller with none (the call narrow) resolves the relative form only.
// `dart:` (the SDK) and every other scheme (`http:`, `file:`) name no file in the tree: no edge, whatever the tree holds.
struct DartPackages
{
    HashMap<std::string, std::vector<std::string>> dirsOf;   // package name → the root-relative directories ("" = the root) declaring it
    [[nodiscard]] bool empty() const noexcept { return dirsOf.empty(); }
};

// The top-level `name:` of a pubspec.yaml: a line that starts with `name:` at column 0 (an indented `name:` belongs to a nested map;
// the key may be quoted),
// its value trimmed of spaces, quotes and a trailing comment. "" when the file declares none.
inline std::string dartPubspecName( std::string_view yaml )
{
    for( std::size_t at = 0; at < yaml.size(); )
    {
        const std::size_t eol  = std::min( yaml.find( '\n', at ), yaml.size() );
        std::string_view  line = yaml.substr( at, eol - at );
        at = eol + 1;
        const bool             isQuoted = line.starts_with( '"' ) || line.starts_with( '\'' );
        const std::string_view key      = line.substr( isQuoted ? 1 : 0, 4 );
        const std::string_view after    = line.substr( std::min<std::size_t>( line.size(), isQuoted ? 6 : 4 ) );
        if( key != "name" || ( isQuoted && ( line.size() < 6 || line[ 5 ] != line[ 0 ] ) ) || !after.starts_with( ':' ) )
        {
            continue;
        }
        line = after.substr( 1 );
        line = line.substr( 0, line.find( " #" ) );
        while( !line.empty() && ( line.front() == ' ' || line.front() == '\t' ) ) { line.remove_prefix( 1 ); }
        while( !line.empty() && ( line.back() == ' ' || line.back() == '\t' || line.back() == '\r' ) ) { line.remove_suffix( 1 ); }
        if( line.size() >= 2 && ( line.front() == '\'' || line.front() == '"' ) && line.back() == line.front() )
        {
            line = line.substr( 1, line.size() - 2 );
        }
        return std::string( line );
    }
    return {};
}

// Every root-relative directory D with an indexed file of `lang` somewhere under D/<dirName>/ (`src` for a Python src layout, `lib` for
// a Dart package; only `lang`'s files count, so a src/ of Rust alone is no Python src layout). The crawl root counts as "" only when
// `rootCounts`: a Dart root package's lib/ is the root's, while a root-level src/ was never read as a Python src layout.
inline HashSet<std::string> layoutDirsOf( const IngestResult& ing, IncludeLang lang, std::string_view dirName, bool rootCounts )
{
    HashSet<std::string> out;
    for( std::uint32_t f = 0; f < std::uint32_t( ing.files.size() ); ++f )
    {
        const std::string_view rel = rootRelPath( ing, f );
        if( includeLangOf( rel ) != lang )
        {
            continue;
        }
        for( std::size_t at = rel.find( dirName ); at != std::string_view::npos; at = rel.find( dirName, at + 1 ) )
        {
            const bool dirEnds   = at + dirName.size() < rel.size() && rel[ at + dirName.size() ] == '/';
            const bool dirStarts = at == 0 ? rootCounts : rel[ at - 1 ] == '/';
            if( dirEnds && dirStarts )
            {
                out.insert( std::string( rel.substr( 0, at == 0 ? 0 : at - 1 ) ) );
            }
        }
    }
    return out;
}

// The package census for `package:` URIs: the name and directory of every indexed pubspec.yaml whose lib/ holds an indexed Dart file
// (a `package:` URI resolves only into lib/, so a pubspec with none, such as a template copy, is no target and must not make a real
// package's name ambiguous). Only an indexed pubspec is read: the tree key pins its content, so an index built over this adjacency can
// be kept (verbfs_slotreg.h, `nowrite=reads`). Empty when the tree holds no Dart file.
inline DartPackages buildDartPackages( const IngestResult& ing )
{
    DartPackages               out;
    const HashSet<std::string> libDirs = layoutDirsOf( ing, IncludeLang::Dart, "lib", /*rootCounts=*/true );   // empty on a tree without Dart: then nothing is read
    for( std::uint32_t f = 0; f < std::uint32_t( ing.files.size() ) && !libDirs.empty(); ++f )
    {
        const std::string_view rel = rootRelPath( ing, f );
        if( ( rel != "pubspec.yaml" && !rel.ends_with( "/pubspec.yaml" ) ) || !libDirs.contains( std::string( includerDir( rel ) ) ) )
        {
            continue;   // not a pubspec, or no Dart file under its lib/: nothing a `package:` URI could reach
        }
        const std::optional<std::string> text = docparse::detail::readWholeFile( diskPath( ing, f ) );
        if( std::string name = text ? dartPubspecName( *text ) : std::string{}; !name.empty() )
        {
            out.dirsOf[ std::move( name ) ].emplace_back( includerDir( rel ) );
        }
    }
    for( auto& [ name, dirs ] : out.dirsOf )
    {
        std::ranges::sort( dirs );   // a deterministic order whatever the crawl order was
    }
    return out;
}

// Several roots: a package directory of another root is refused before the lookup, whose disk probe joins the directory to the
// IMPORTER's root (`dep/lib/a.dart` would land on the importer root's own `dep/lib/a.dart`). One root (no `ws`): every directory.
inline bool dartPackageInImporterRoot( std::string_view dir, const WsIncludeCtx* ws, std::uint32_t includerFileId ) noexcept
{
    if( ws == nullptr )
    {
        return true;
    }
    return includerFileId < ws->fileRoot->size() && pathIsUnder( dir, ws->rootLabels[ ( *ws->fileRoot )[ includerFileId ] ] );
}

// A `..` segment anywhere in a slash-separated path (`..`, `../a`, `a/..`, `a/../b`); `..x` and `x..` are names, not segments.
inline bool pathHasDotDotSegment( std::string_view path ) noexcept
{
    return path == ".." || path.starts_with( "../" ) || path.ends_with( "/.." ) || path.find( "/../" ) != std::string_view::npos;
}

inline std::uint32_t resolveDartImport( std::string_view includerPath, std::string_view target, const HashMap<std::string, std::uint32_t>& fileIndex,
                                        const DartPackages* packages, const WsIncludeCtx* ws = nullptr, std::uint32_t includerFileId = kNoFile )
{
    if( target.empty() || target.front() == '/' )
    {
        return kNoFile;
    }
    constexpr std::string_view kPackage = "package:";
    if( !target.starts_with( kPackage ) )
    {
        if( target.find( ':' ) != std::string_view::npos )
        {
            return kNoFile;   // `dart:io`, `http://…`, `file:///…`: no file in the tree
        }
        return joinNormalizeLookup( includerDir( includerPath ), target, fileIndex, ws, includerFileId );
    }
    const std::string_view rest  = target.substr( kPackage.size() );
    const std::size_t      slash = rest.find( '/' );
    if( packages == nullptr || slash == std::string_view::npos || slash == 0 || slash + 1 == rest.size() )
    {
        return kNoFile;
    }
    const auto dirs = packages->dirsOf.find( std::string( rest.substr( 0, slash ) ) );
    if( dirs == packages->dirsOf.end() )
    {
        return kNoFile;   // a pub package outside the tree (`package:flutter/…`): unresolved, never guessed
    }
    const std::string_view path = rest.substr( slash + 1 );
    if( pathHasDotDotSegment( path ) )
    {
        return kNoFile;   // `package:foo/../secret/s.dart` would climb out of foo's lib/: no package file, never a guess
    }
    const auto under = [ & ]( const std::string& dir ) { return dir.empty() || ( includerPath.starts_with( dir ) && includerPath.size() > dir.size() && includerPath[ dir.size() ] == '/' ); };
    UniqueProbe p;
    std::size_t holders = 0;
    for( const std::string& dir : dirs->second )
    {
        holders += under( dir ) ? 1u : 0u;
    }
    for( const std::string& dir : dirs->second )
    {
        if( ( dirs->second.size() == 1 || ( holders == 1 && under( dir ) ) ) && dartPackageInImporterRoot( dir, ws, includerFileId ) )
        {
            p.consider( joinNormalizeLookup( dir.empty() ? std::string( "lib" ) : dir + "/lib", path, fileIndex, ws, includerFileId ) );
        }
    }
    return p.result();
}

// ── Ruby Step-A — SOUND. Two rules behind one spelling, told apart by a LEADING DOT (the extractor
// normalizes `require_relative "x"` to `./x`; see ingest_relations.h::rubyRequireTarget):
//   * a dotted specifier is relative to the requiring FILE — the exact analogue of a C quote-include;
//   * a bare specifier is searched on $LOAD_PATH, which this tool does not have. It probes the crawl root
//     plus the four directories that are on it in practice (`lib/` for every gem by RubyGems convention,
//     `app/`, `test/`, `spec/`), unique-or-degrade.
// `.rb` is appended when the specifier does not already carry it, and the verbatim spelling is probed
// first for the `require "x.rb"` form.
//
// A bare specifier that resolves to nothing — `require "json"`, `require "rails"` — is EXTERNAL, not
// unresolved: it names a gem outside the indexed tree, exactly as a bare TS specifier names a node_modules
// package. Both produce the same thing here (no edge), and the distinction is stated rather than encoded
// because this layer emits FILE edges only; the name-level census that spends `external=` vs `unresolved=`
// is graph.h's, and it is not fed by Ruby requires this round (see the ROUND FLOOR note in
// buildPreciseIncludeAdjWithContext).
inline std::uint32_t resolveRubyRequire( std::string_view includerPath, std::string_view target,
                                         const HashMap<std::string, std::uint32_t>& fileIndex,
                                         const WsIncludeCtx* ws = nullptr, std::uint32_t includerFileId = kNoFile )
{
    if( target.empty() )
    {
        return kNoFile;
    }
    const bool  hasRb = ( target.size() > 3 && target.substr( target.size() - 3 ) == ".rb" );
    std::string withRb( target );
    if( !hasRb ) { withRb += ".rb"; }

    UniqueProbe p;
    if( target.front() == '.' )                       // require_relative (and a dotted `require`) — file-relative
    {
        const std::string_view dir = includerDir( includerPath );
        p.consider( joinNormalizeLookup( dir, withRb, fileIndex, ws, includerFileId ) );
        if( hasRb )
        {
            p.consider( joinNormalizeLookup( dir, target, fileIndex, ws, includerFileId ) );
        }
        return p.result();
    }
    static constexpr std::string_view kLoadRoots[] = { "", "lib/", "app/", "test/", "spec/" };
    for( const std::string_view r : kLoadRoots )
    {
        probeUpward( includerDir( includerPath ), std::string( r ) + withRb, p, fileIndex, ws, includerFileId );
    }
    return p.result();
}

// ── Elixir Step-A — SOUND, and the only one of the four that uses EVIDENCE instead of a convention.
// `MyApp.Foo` conventionally lives at `lib/my_app/foo.ex`, and a path rule could be written for it
// (CamelCase → snake_case, `lib/` prefix). It is not written, because the corpus already STATES where
// each module lives: every Elixir file carries a `defmodule MyApp.Foo` whose captured symbol name is the
// full dotted module. The index built from those definitions resolves umbrella apps, `test/support/`,
// generated paths and any other layout the convention would have missed — and it can never invent a
// module that does not exist. Two files defining one module ⇒ ambiguous ⇒ kNoFile (the index stores the
// same `kNoFile - 1` tombstone every other Step-A uses).
// A module the index does not hold (`Logger`, `Ecto.Query`, `GenServer`) is outside the tree: no edge.
inline std::uint32_t resolveElixirModule( std::string_view target, const HashMap<std::string, std::uint32_t>* moduleIndex )
{
    if( target.empty() || moduleIndex == nullptr )
    {
        return kNoFile;
    }
    const auto it = moduleIndex->find( std::string( target ) );
    if( it == moduleIndex->end() || it->second == kNoFile - 1 )
    {
        return kNoFile;
    }
    return it->second;
}

// The Elixir module index (kParserVer 81): `defmodule MyApp.Foo` → the file that holds it. Built from the
// corpus's OWN definitions, never from a name→path convention — see resolveElixirModule for why. A module
// two files define is tombstoned `kNoFile - 1` (ambiguous ⇒ no edge), the same unique-or-degrade rule every
// other Step-A applies, applied at index-build time instead of probe time.
//
// Built ONLY when the corpus actually holds an Elixir directive, and EMPTY otherwise: on a tree with no
// `.ex`/`.exs` includer this is one pass over `ing.includes` that finds nothing and allocates nothing, so
// every other language's cost is unchanged. An empty result is the caller's signal to pass nullptr.
//
// Resolve Elixir file dependencies from declared module identities, independent of the file layout.
// Lexical aliases are already expanded at ingest. Function calls use ElixirResolver's separate
// module/name/arity index; this unique-module index serves --deps/--arch/--impact/--cochange.
inline HashMap<std::string, std::uint32_t> buildElixirModuleIndex( const IngestResult& ing )
{
    PROFILE_SCOPE_DESCRIBE( "resolve/elixir: module index" );
    HashMap<std::string, std::uint32_t> modules;
    const std::uint32_t F = std::uint32_t( ing.files.size() );
    bool anyElixirDirective = false;
    for( const Include& inc : ing.includes )
    {
        if( inc.fileId < F && includeLangOf( ing.files[ inc.fileId ] ) == IncludeLang::Elixir )
        {
            anyElixirDirective = true;
            break;
        }
    }
    if( !anyElixirDirective )
    {
        return modules;
    }
    modules.reserve( ing.files.size() );
    for( const Symbol& s : ing.symbols )
    {
        if( s.lang != Lang::Elixir || !s.scope.empty() || s.name.empty() || s.fileId >= F
            || ( s.kind != SymKind::Other && s.kind != SymKind::Class && !isStructOrNamedType( s.kind ) && s.kind != SymKind::Interface ) )
        {
            continue;   // only module/protocol/struct containers, never attributes or type declarations
        }
        const auto [ it, inserted ] = modules.try_emplace( s.name, s.fileId );
        if( !inserted && it->second != s.fileId )
        {
            it->second = kNoFile - 1;   // two files define this module → ambiguous, never choose one
        }
    }
    return modules;
}

// ─── Ruby constant index (parser version 82) ─────────────────────────────────────────────────────────────
// The Ruby twin of the Elixir defmodule index, for the spellings a Rails codebase actually depends through:
// `class X < Base`, `include M` / `extend M` / `prepend M`, and the path-less `autoload :Name` — captured
// as Include records with isSymbolic set (ingest_relations.h) and resolved HERE, never by a path probe.
// Two rules, both Ruby's own:
//   * DEFINERS. Every class/module OPEN the corpus holds (ing.constOpens, model.h) is given its fully-
//     qualified constant: an open's nesting is its enclosing opens by BYTE-SPAN containment (the same
//     containment that attributes a Reference to its def), `::X` is absolute, and a compact `class A::B`
//     nested in `module X` names X::A::B when the tree opens X::A anywhere, else ::A::B — Module.nesting
//     first, then Object, which is what Ruby does. An open whose body holds nothing but nested opens
//     (`namespaceOnly`) is a NAMESPACE WRAPPER: it nests, but it defines nothing and is not a definer.
//     A constant is then indexed to the SORTED set of files that give it a body. One file — the common
//     case, 2628 of 2633 constants on a 3532-file Rails app. Several — a genuine reopening (a monkey patch,
//     a decorator, a core_ext) — and a reference edges to EVERY one of them: change any and the constant
//     changes, which is what --deps measures. Except from a file that is ITSELF a definer: it depends on its
//     own definition, never on another reopening (the dependency graph only; the call narrow keeps all). That is MULTIPLICITY (every answer is right), deliberately
//     distinct from the specifier AMBIGUITY every other Step-A degrades on (`require "shared"` answered by
//     two files: exactly one is right and this tool cannot tell which). Only the latter resolves to nothing.
//   * REFERENCES. A written constant `Name::Sub` at a site whose lexical nesting is [A, A::B] is looked
//     up as A::B::Name::Sub, then A::Name::Sub, then Name::Sub — innermost first, first hit wins. `::Name`
//     skips the nesting. The site's nesting comes from Include::byte by containment; a superclass carries
//     its CLASS's own start byte, which containment reads as outside that class — the superclass expression
//     is evaluated in the enclosing scope, exactly as Ruby does.
// FLOORS (test/rubyconstcheck.sh pins each): the ancestor half of Ruby lookup (a constant inherited from a
// superclass or an included module) is not walked; `Point = Struct.new(…)` aliases are not opens and are
// not indexed; `const_get` / string-built constants are never read.
// Built ONLY when the corpus holds a symbolic directive, EMPTY otherwise: on any non-Ruby tree this is one
// pass over ing.includes that finds nothing and allocates nothing.
struct RubyOpenRec
{
    std::uint32_t startByte     = 0;
    std::uint32_t endByte       = 0;
    std::uint32_t parent        = kNoFile;   // index into the same file's opens; kNoFile at top level
    bool          namespaceOnly = false;
    std::string   written;
    std::string   fqn;                       // the resolved fully-qualified constant
};

struct RubyConstantIndex
{
    std::vector<std::vector<RubyOpenRec>>                          opensByFile;   // per file, sorted by (startByte asc, endByte desc)
    HashMap<std::string, std::pair<std::uint32_t, std::uint32_t>>  spans;         // FQN → (offset, count) into `files` — SoA, one flat table
    std::vector<std::uint32_t>                                     files;         // definer fileIds, sorted inside each span
    bool empty() const noexcept { return spans.empty(); }
};

inline bool rubyConstIsAbsolute( std::string_view w ) noexcept
{
    return w.size() > 2 && w[0] == ':' && w[1] == ':';
}

// The innermost open of `opens` whose span contains `byte` STRICTLY after its start (kNoFile when none). The
// last open that starts at or before `byte` is found by binary search; when it has already closed, the
// containing open is on its parent chain (opens are properly nested), so the walk is ancestors only.
inline std::uint32_t rubyInnermostOpen( const std::vector<RubyOpenRec>& opens, std::uint32_t byte ) noexcept
{
    const auto it = rw::sortutil::upperBound( opens.begin(), opens.end(), byte,
                                      []( std::uint32_t b, const RubyOpenRec& o ) noexcept { return b < o.startByte; } );
    if( it == opens.begin() )
    {
        return kNoFile;
    }
    std::uint32_t i = std::uint32_t( it - opens.begin() ) - 1u;
    while( i != kNoFile && !( opens[ i ].startByte < byte && byte < opens[ i ].endByte ) )
    {
        i = opens[ i ].parent;
    }
    return i;
}

// The constant index of every class/module the tree opens, whether or not anything names one (buildRubyConstantIndex
// below is the gated form the resolver reads; graph.h buildRubyTypedReceivers reads this one when that one is empty).
inline RubyConstantIndex rubyConstantIndexOf( const IngestResult& ing )
{
    PROFILE_SCOPE_DESCRIBE( "resolve/ruby: constant index" );
    RubyConstantIndex ix;
    if( ing.constOpens.empty() )
    {
        return ix;
    }
    const std::uint32_t F = std::uint32_t( ing.files.size() );
    ix.opensByFile.resize( F );
    for( const ConstOpen& co : ing.constOpens )
    {
        if( co.fileId < F )
        {
            ix.opensByFile[ co.fileId ].push_back( RubyOpenRec{ co.startByte, co.endByte, kNoFile, co.namespaceOnly, co.written, {} } );
        }
    }

    // Pass 1 — per file: canonical order, parent links by containment, and the NAIVE constant of every open
    // (nesting joined as written). The naive set is the existence oracle pass 2 consults.
    HashMap<std::string, char> naive;
    for( std::uint32_t f = 0; f < F; ++f )
    {
        std::vector<RubyOpenRec>& opens = ix.opensByFile[ f ];
        std::sort( opens.begin(), opens.end(), []( const RubyOpenRec& a, const RubyOpenRec& b ) noexcept
                   { return a.startByte != b.startByte ? a.startByte < b.startByte : a.endByte > b.endByte; } );
        std::vector<std::uint32_t> stack;
        for( std::uint32_t i = 0; i < opens.size(); ++i )
        {
            while( !stack.empty() && opens[ stack.back() ].endByte <= opens[ i ].startByte )
            {
                stack.pop_back();
            }
            opens[ i ].parent = stack.empty() ? kNoFile : stack.back();
            const std::string_view w = opens[ i ].written;
            if( rubyConstIsAbsolute( w ) )
            {
                opens[ i ].fqn.assign( w.substr( 2 ) );
            }
            else if( opens[ i ].parent == kNoFile )
            {
                opens[ i ].fqn.assign( w );
            }
            else
            {
                opens[ i ].fqn = opens[ opens[ i ].parent ].fqn; opens[ i ].fqn += "::"; opens[ i ].fqn += w;
            }
            naive.try_emplace( opens[ i ].fqn, 1 );
            stack.push_back( i );
        }
    }

    // Pass 2 — the FINAL constant, top-down (a parent precedes its children in start-byte order, so every
    // parent's fqn is final when a child reads it). Only a compact name nested in an open (`class A::B`
    // inside `module X`) differs from its naive form: its head `A` is looked up Module.nesting-first against
    // the naive set, then falls to Object (top level) — which is where Ruby's own lookup ends up.
    std::vector<std::pair<std::string, std::uint32_t>> definers;
    for( std::uint32_t f = 0; f < F; ++f )
    {
        std::vector<RubyOpenRec>& opens = ix.opensByFile[ f ];
        for( std::uint32_t i = 0; i < opens.size(); ++i )
        {
            RubyOpenRec&           o = opens[ i ];
            const std::string_view w = o.written;
            if( rubyConstIsAbsolute( w ) )
            {
                o.fqn.assign( w.substr( 2 ) );
            }
            else if( o.parent == kNoFile )
            {
                o.fqn.assign( w );
            }
            else if( const std::size_t sep = w.find( "::" ); sep == std::string_view::npos )
            {
                o.fqn = opens[ o.parent ].fqn; o.fqn += "::"; o.fqn += w;
            }
            else
            {
                const std::string_view head = w.substr( 0, sep );
                std::string            probe;
                bool                   found = false;
                for( std::uint32_t k = o.parent; k != kNoFile; k = opens[ k ].parent )
                {
                    probe = opens[ k ].fqn; probe += "::"; probe += head;
                    if( naive.find( probe ) != naive.end() )
                    {
                        o.fqn = opens[ k ].fqn; o.fqn += "::"; o.fqn += w;
                        found = true;
                        break;
                    }
                }
                if( !found )
                {
                    o.fqn.assign( w );   // Object-level: the tree opens no X::A on the chain, so `A::B` is ::A::B
                }
            }
            if( !o.namespaceOnly )
            {
                definers.emplace_back( o.fqn, f );
            }
        }
    }

    // The SoA span table: one flat, sorted list of definer fileIds; each constant owns a contiguous run.
    rw::sortutil::sortUnique( definers );
    ix.files.reserve( definers.size() );
    for( std::size_t i = 0; i < definers.size(); )
    {
        std::size_t j = i;
        while( j < definers.size() && definers[ j ].first == definers[ i ].first )
        {
            ix.files.push_back( definers[ j ].second );
            ++j;
        }
        ix.spans.emplace( definers[ i ].first, std::pair<std::uint32_t, std::uint32_t>{ std::uint32_t( i ), std::uint32_t( j - i ) } );
        i = j;
    }
    return ix;
}

// The constant index the resolver reads: empty unless a symbolic directive exists (a tree that names no constant needs none).
inline RubyConstantIndex buildRubyConstantIndex( const IngestResult& ing )
{
    const bool anySymbolic = std::any_of( ing.includes.begin(), ing.includes.end(), []( const Include& inc ) noexcept { return inc.isSymbolic; } );
    return anySymbolic ? rubyConstantIndexOf( ing ) : RubyConstantIndex {};
}

// Resolve one symbolic Ruby directive to its (offset, count) run in `ix.files` — {0,0} when nothing in the
// tree defines it. `memo` is keyed by (the WHOLE nesting chain, written target): two sites with the same
// Module.nesting and spelling — the whole of a Rails controller's `include`s, every model's `< ApplicationRecord`
// — resolve once. The key must be the chain, not its innermost open: `module A; module B` and the compact
// `module A::B` share the innermost FQN A::B but look `Name` up along different chains (A::B::Name, A::Name,
// Name vs A::B::Name, Name), so keying on the innermost open alone let whichever site came first fix the other's
// answer — and cold and warm caches visit the sites in different orders (test/rubyconstcheck.sh pins both).
// Deterministic: a pure function of the index and the site.
inline std::pair<std::uint32_t, std::uint32_t> resolveRubyConstant( const RubyConstantIndex& ix,
                                                                    HashMap<std::string, std::pair<std::uint32_t, std::uint32_t>>& memo,
                                                                    std::uint32_t fileId, std::uint32_t byte, std::string_view written )
{
    static constexpr std::pair<std::uint32_t, std::uint32_t> kNone{ 0u, 0u };
    if( written.empty() || ix.empty() || fileId >= ix.opensByFile.size() )
    {
        return kNone;
    }
    const std::vector<RubyOpenRec>& opens = ix.opensByFile[ fileId ];
    const std::uint32_t             inner = rubyInnermostOpen( opens, byte );
    std::string key;
    for( std::uint32_t k = inner; k != kNoFile; k = opens[ k ].parent )
    {
        key += opens[ k ].fqn;
        key += '\x1e'; // one segment per open on the chain — the whole Module.nesting, innermost first
    }
    key += '\x1f';
    key += written;
    if( const auto hit = memo.find( key ); hit != memo.end() )
    {
        return hit->second;
    }
    std::pair<std::uint32_t, std::uint32_t> result = kNone;
    const auto lookup = [ &ix, &result ]( const std::string& fqn ) noexcept
    {
        const auto it = ix.spans.find( fqn );
        if( it == ix.spans.end() )
        {
            return false;
        }
        result = it->second;
        return true;
    };
    if( rubyConstIsAbsolute( written ) )
    {
        lookup( std::string( written.substr( 2 ) ) );
    }
    else
    {
        std::string cand;
        bool        found = false;
        for( std::uint32_t k = inner; k != kNoFile && !found; k = opens[ k ].parent )
        {
            cand = opens[ k ].fqn; cand += "::"; cand += written;
            found = lookup( cand );
        }
        if( !found )
        {
            lookup( std::string( written ) );
        }
    }
    memo.emplace( std::move( key ), result );
    return result;
}

// COUPLING-NARROW-A (fix round 1): the definer run (resolveRubyConstant's (offset, count) into ix.files) a symbolic Ruby
// directive edges to — EMPTY when the file naming the constant is itself one of its definers. Such a file depends on its own
// definition, so the DEPENDENCY graph draws no edge to the constant's other definers: two engines that each reopen Rake::Task
// and subclass it are not coupled through it. The call narrow (forCallNarrow) keeps every definer: a bare call inside such a
// class may land on a method another reopening defines.
inline std::pair<std::uint32_t, std::uint32_t> rubyDefinersToEdge( const RubyConstantIndex&                                         ix,
                                                                   HashMap<std::string, std::pair<std::uint32_t, std::uint32_t>>& memo,
                                                                   const Include& inc, bool forCallNarrow )
{
    const auto [ off, cnt ] = resolveRubyConstant( ix, memo, inc.fileId, inc.byte, inc.target );
    const auto definers     = std::span<const std::uint32_t>( ix.files ).subspan( off, cnt );
    const bool ownConstant  = !forCallNarrow && rw::sortutil::binarySearch( definers.begin(), definers.end(), inc.fileId );
    return ownConstant ? std::pair<std::uint32_t, std::uint32_t>{ 0u, 0u } : std::pair{ off, cnt };
}

// ─── Ruby base SCOPING (test/rubyinheritcheck.sh floor (c)) ────────────────────────────────────────────────
// A Ruby inherit reference is found by NAME — its final segment, the byName key every language's bases use —
// and that name alone cannot tell `class Rec < ActiveRecord::Base` from the tree's own `Space::Base`: before
// this, the out-of-tree base landed on every in-tree `Base` as an implementor AND fed the resolver's base walk.
// This table scopes each one with Ruby's own lookup. The superclass AS WRITTEN is already on record — the
// symbolic Include every `class X < Y` emits (ingest_relations.h, parser version 82), at the class's own start
// byte — so no new extraction is needed: the inherit ref is joined to it through the derived class's open
// (the innermost open containing the ref), and the written name is looked up innermost-first along the
// ENCLOSING nesting, then at the top level, `::X` absolute — resolveRubyConstant's order. Against what: every
// open the tree holds, WRAPPERS INCLUDED — `class Outer; class Nested; end; end` defines nothing of Outer and
// is no definer in the #57 index, but it is a class a base can name, so the definer table is the wrong oracle
// here. The bases are then the class symbols whose OWN open carries the resolved constant — read from
// `classesByFqn`, NOT from buildGraph's byName: byName has been through the C-family decl/def collapse, which
// takes a body-less `class Base < StandardError; end` for a forward declaration and drops it whenever a
// same-named class with a body exists (activerecord's Encryption::Errors::Base lost all six of its subclasses
// to rails/generators' Base that way). Ruby has no forward declarations; every open is the class. A written
// base the tree never opens resolves to nothing, and the reference then mints no implementor row and no CHA edge.
// Any reference the join cannot place (no open around it, no superclass directive at that open) stays on the
// byName rule — the pre-scoping answer, never a guess in either direction — and is COUNTED by `disclosure` below
// (RubyBaseScopeDisclosure), which buildGraph copies to Graph::rubyBasesUnscoped: the gauge attribute
// ruby_bases_unscoped=N, absent at zero (graphlegend.h graphGaugeAttrXml/Json, test/rubyinheritcheck.sh).
// Built only when the corpus holds a Ruby inherit reference or a main-object mixin (LocalBindKind::RubyMainMixin); empty otherwise.
//
// The sink models Diagnostics::DisclosureSink: one reason, one count, read by the emitter as the gauge attribute.
struct RubyBaseScopeDisclosure
{
    enum class DisclosureWhy : std::uint8_t
    {
        NoSuperclassDirective   // an inherit reference with no superclass directive at its class open
    };
    std::uint32_t unscoped = 0;   // ruby_bases_unscoped=
    void disclose( DisclosureWhy ) noexcept { ++unscoped; }
};

struct RubyBaseScope
{
    RubyBaseScopeDisclosure                       disclosure;    // the references left on the byName rule
    RubyConstantIndex                             ix;
    HashMap<std::string, char>                    opened;        // the constant of EVERY open, wrapper or not
    HashMap<std::uint32_t, std::string>           baseFqn;       // reference index → resolved base constant (EMPTY
                                                                 // when the tree opens no such constant); find-only
    HashMap<std::string, rw::SmallVec<NodeId, 2>> classesByFqn;  // constant → the Ruby symbols whose own open it is
    std::vector<char>                             mixinRefs;     // per reference: 1 ⇒ read off an include/extend/prepend
                                                                 // (parser version 131); empty when the tree has none

    // nullptr: not a scoped Ruby base — the byName rule stands. Otherwise the resolved constant (empty = none).
    const std::string* resolvedBase( std::size_t refIdx ) const noexcept
    {
        const auto it = baseFqn.find( std::uint32_t( refIdx ) );
        return it != baseFqn.end() ? &it->second : nullptr;
    }

    // The constant of a Ruby class symbol's own open; nullptr when no open of that name starts the symbol.
    const std::string* fqnOfSymbol( const Symbol& s ) const noexcept
    {
        if( s.fileId >= ix.opensByFile.size() )
        {
            return nullptr;
        }
        const std::vector<RubyOpenRec>& opens = ix.opensByFile[ s.fileId ];
        const std::uint32_t             o     = rubyInnermostOpen( opens, s.sigStartByte + 1u );   // strict at the start
        if( o == kNoFile )
        {
            return nullptr;
        }
        const std::string_view w   = opens[ o ].written;
        const std::size_t      cut = w.rfind( "::" );
        if( ( cut == std::string_view::npos ? w : w.substr( cut + 2 ) ) != s.name )
        {
            return nullptr;
        }
        return &opens[ o ].fqn;
    }

    // The implementor a Ruby class stands as: the lowest-id symbol of its constant with its own kind. A class REOPENED
    // with its superclass repeated (`class Reop < Parent … end`, twice) is two symbols and one constant, so both opens
    // collapse onto one row instead of listing the class twice. `id` itself when its open is not indexed.
    NodeId canonicalClass( const IngestResult& ing, NodeId id ) const noexcept
    {
        const std::string* fqn = fqnOfSymbol( ing.symbols[ id ] );
        if( fqn == nullptr )
        {
            return id;
        }
        const auto it = classesByFqn.find( *fqn );
        if( it == classesByFqn.end() )
        {
            return id;
        }
        for( NodeId cand : it->second )   // id order → the first match is the lowest id
        {
            if( ing.symbols[ cand ].kind == ing.symbols[ id ].kind )
            {
                return cand;
            }
        }
        return id;
    }
};

// Every `class X < Y`'s written superclass, keyed by (fileId, the class's own start byte) — the symbolic directive
// #57 records at that byte. Find-only, so its bucket order never reaches output.
inline HashMap<std::uint64_t, const std::string*> rubySuperclassSites( const IngestResult& ing, const RubyConstantIndex& ix )
{
    HashMap<std::uint64_t, const std::string*> sites;
    for( const Include& inc : ing.includes )
    {
        if( inc.isSymbolic && inc.fileId < ix.opensByFile.size() && !ix.opensByFile[ inc.fileId ].empty() )
        {
            sites.try_emplace( ( std::uint64_t( inc.fileId ) << 32 ) | inc.byte, &inc.target );   // first directive at a byte wins
        }
    }
    return sites;
}

// Ruby's lookup of a written base from the derived class open `derived`: `::X` absolute, else innermost-first
// along the ENCLOSING nesting (the superclass is evaluated before the class opens), then the top level. Returns
// the constant the tree opens, or empty when it opens none — passing over `skip`: the superclass join names the derived
// class's own constant there, as no class is its own superclass (`class SchemaCreation < SchemaCreation` inside
// `module MySQL` names the outer SchemaCreation; parser version 145, test/rubyclassrecvcheck.sh).
// Stated floor — a QUALIFIED name is looked up whole: `class X < Mod::B` tries `<nesting>::Mod::B` innermost-first,
// then `Mod::B`. Ruby resolves only the FIRST segment lexically and the rest strictly inside it, so where an
// enclosing `Outer::Mod` exists without a `B`, Ruby raises NameError while this falls through to a top-level
// `Mod::B`. That code cannot load, so the difference only shows in a tree that is already broken.
inline std::string rubyResolveBaseConstant( const HashMap<std::string, char>& opened, const std::vector<RubyOpenRec>& opens,
                                            std::uint32_t derived, std::string_view written, std::string_view skip = {} )
{
    const auto isOpened = [ &opened, skip ]( const std::string& c ) { return c != skip && opened.find( c ) != opened.end(); };
    if( rubyConstIsAbsolute( written ) )
    {
        std::string abs( written.substr( 2 ) );
        return isOpened( abs ) ? abs : std::string{};
    }
    for( std::uint32_t k = opens[ derived ].parent; k != kNoFile; k = opens[ k ].parent )
    {
        std::string cand = opens[ k ].fqn;
        cand += "::";
        cand += written;
        if( isOpened( cand ) )
        {
            return cand;
        }
    }
    std::string top( written );
    return isOpened( top ) ? top : std::string{};
}

// THE TEST SEAM (#325). RIPWIRE_TEST_RUBY_BASE_UNSCOPED=1 makes the join below find NO superclass directive for any
// Ruby inherit reference, so every one takes the byName fallback and is counted. No well-formed input is known to
// reach that fallback (a class open with a superclass records its directive at that open), so this is the one way
// test/rubyinheritcheck.sh can pin the count and the ruby_bases_unscoped= attribute it feeds. Any other value, or
// unset, is no seam; test/lib/clean-env.sh clears it. Read once.
inline bool rubyBaseUnscopedTestSeam() noexcept
{
    static const bool on = []() noexcept
    {
        const char* const env = std::getenv( "RIPWIRE_TEST_RUBY_BASE_UNSCOPED" );
        return env != nullptr && std::string_view( env ) == "1";
    }();
    return on;
}

// One symbolic directive's site: its byte and its constant as written.
struct RubyDirectiveSite
{
    std::uint32_t      byte   = 0;
    const std::string* target = nullptr;
};

// Every symbolic directive that is not a value use, per file in byte order — the records a MIXIN reference is joined to
// (parser version 131 put the reference at its constant from captureRubyMixinBases; since 173 the capture does; the directive sits at
// its `include` call). Stable, so two constants of one `include A, B` keep their source order at their shared byte.
inline std::vector<std::vector<RubyDirectiveSite>> rubyDirectiveSitesByFile( const IngestResult& ing, const RubyConstantIndex& ix )
{
    std::vector<std::vector<RubyDirectiveSite>> byFile( ix.opensByFile.size() );
    for( const Include& inc : ing.includes )
    {
        if( inc.isSymbolic && !inc.isValueUse && inc.fileId < byFile.size() )
        {
            byFile[ inc.fileId ].push_back( { inc.byte, &inc.target } );
        }
    }
    for( std::vector<RubyDirectiveSite>& v : byFile )
    {
        std::stable_sort( v.begin(), v.end(), []( const RubyDirectiveSite& a, const RubyDirectiveSite& b ) noexcept { return a.byte < b.byte; } );
    }
    return byFile;
}

// The mixin directive a Ruby inherit reference at `r` was read off, or nullptr when it is no mixin (a superclass): the
// nearest directive at or before the reference, strictly inside the same open `derived` (a superclass's directive sits AT
// the open's own start byte, so the strict bound leaves it out), whose constant ends in the reference's name.
inline const std::string* rubyMixinDirectiveOf( const std::vector<RubyDirectiveSite>& sites, const std::vector<RubyOpenRec>& opens,
                                                std::uint32_t derived, const Reference& r ) noexcept
{
    auto it = rw::sortutil::upperBound( sites.begin(), sites.end(), r.startByte,
                                []( std::uint32_t b, const RubyDirectiveSite& s ) noexcept { return b < s.byte; } );
    while( it != sites.begin() )
    {
        --it;
        if( it->byte <= opens[ derived ].startByte )
        {
            return nullptr;
        }
        const std::string_view w   = *it->target;
        const std::size_t      cut = w.rfind( "::" );
        if( rubyInnermostOpen( opens, it->byte ) == derived && ( cut == std::string_view::npos ? w : w.substr( cut + 2 ) ) == r.calleeName )
        {
            return it->target;
        }
    }
    return nullptr;
}

// Ruby's lookup of a MIXIN's constant: an `include M` in a class body is evaluated INSIDE the class, so the class's own
// scope is searched first (`Outer::M` for `class Outer; include M`), then the enclosing nesting and the top level
// exactly as a superclass's (rubyResolveBaseConstant).
inline std::string rubyResolveMixinConstant( const HashMap<std::string, char>& opened, const std::vector<RubyOpenRec>& opens,
                                             std::uint32_t derived, std::string_view written )
{
    if( !rubyConstIsAbsolute( written ) )
    {
        std::string inside = opens[ derived ].fqn;
        inside += "::";
        inside += written;
        if( opened.find( inside ) != opened.end() )
        {
            return inside;
        }
    }
    return rubyResolveBaseConstant( opened, opens, derived, written );
}

// The mixin half of the join (parser version 131), run before the superclass half below: each Ruby inherit reference read
// off an `include`/`extend`/`prepend` gets its constant from rubyResolveMixinConstant. The superclass half then skips the
// references this one scoped. The test seam leaves every reference to the superclass half, which discloses it.
inline void rubyScopeMixinReferences( RubyBaseScope& sc, const IngestResult& ing )
{
    if( rubyBaseUnscopedTestSeam() )
    {
        return;
    }
    const std::vector<std::vector<RubyDirectiveSite>> sites = rubyDirectiveSitesByFile( ing, sc.ix );
    for( std::size_t i = 0; i < ing.references.size(); ++i )
    {
        const Reference& r = ing.references[ i ];
        if( !r.isInherit || r.lang != Lang::Ruby || r.fileId >= sc.ix.opensByFile.size() )
        {
            continue;
        }
        const std::vector<RubyOpenRec>& opens   = sc.ix.opensByFile[ r.fileId ];
        const std::uint32_t             derived = rubyInnermostOpen( opens, r.startByte );
        if( const std::string* mixin = ( derived == kNoFile ) ? nullptr : rubyMixinDirectiveOf( sites[ r.fileId ], opens, derived, r ) )
        {
            sc.baseFqn.emplace( std::uint32_t( i ), rubyResolveMixinConstant( sc.opened, opens, derived, *mixin ) );
            sc.mixinRefs.resize( ing.references.size(), 0 );   // sized once, on the first mixin
            sc.mixinRefs[ i ] = 1;
        }
    }
}

// Joins each Ruby inherit reference to the superclass directive at its derived class's open and records the
// resolved base constant in `sc.baseFqn`. A reference the join cannot place is left out — the byName rule stands.
inline void rubyScopeBaseReferences( RubyBaseScope& sc, const IngestResult& ing )
{
    const HashMap<std::uint64_t, const std::string*> sites = rubySuperclassSites( ing, sc.ix );
    for( std::size_t i = 0; i < ing.references.size(); ++i )
    {
        const Reference& r = ing.references[ i ];
        if( !r.isInherit || r.lang != Lang::Ruby || r.fileId >= sc.ix.opensByFile.size() )
        {
            continue;
        }
        if( sc.baseFqn.find( std::uint32_t( i ) ) != sc.baseFqn.end() )
        {
            continue;   // a mixin, scoped by rubyScopeMixinReferences
        }
        const std::vector<RubyOpenRec>& opens   = sc.ix.opensByFile[ r.fileId ];
        const std::uint32_t             derived = rubyInnermostOpen( opens, r.startByte );
        const auto                      site    = ( derived == kNoFile || rubyBaseUnscopedTestSeam() ) ? sites.end() : sites.find( ( std::uint64_t( r.fileId ) << 32 ) | opens[ derived ].startByte );
        if( site == sites.end() )
        {
            DISCLOSE( sc.disclosure, RubyBaseScopeDisclosure::DisclosureWhy::NoSuperclassDirective,
                      "Ruby inherit reference with no superclass directive at its class open: base left on the byName rule" );
            continue;
        }
        sc.baseFqn.emplace( std::uint32_t( i ), rubyResolveBaseConstant( sc.opened, opens, derived, *site->second, opens[ derived ].fqn ) );
    }
}

// The constants a tree opens, with no base scoped yet: the index, every open's constant, and each constant's symbols.
// ruby_frameworks.h reads this alone in a tree that writes no Ruby base.
inline RubyBaseScope rubyConstantScope( const IngestResult& ing )
{
    RubyBaseScope sc;
    sc.ix = buildRubyConstantIndex( ing );
    for( const std::vector<RubyOpenRec>& opens : sc.ix.opensByFile )
    {
        for( const RubyOpenRec& o : opens )
        {
            sc.opened.try_emplace( o.fqn, 1 );
        }
    }
    for( const Symbol& s : ing.symbols )
    {
        const std::string* fqn = ( s.lang == Lang::Ruby ) ? sc.fqnOfSymbol( s ) : nullptr;
        if( fqn != nullptr )
        {
            sc.classesByFqn[ *fqn ].push_back( s.id );   // ids ascending → each list is in id order
        }
    }
    return sc;
}

inline RubyBaseScope buildRubyBaseScope( const IngestResult& ing )
{
    const auto isRubyBase = []( const Reference& r ) noexcept { return r.isInherit && r.lang == Lang::Ruby; };
    const auto isMainMixin = []( const Binding& b ) noexcept { return b.kind == LocalBindKind::RubyMainMixin; };   // graph.h rubyMainObjectMixins reads classesByFqn too
    if( std::none_of( ing.references.begin(), ing.references.end(), isRubyBase ) && std::none_of( ing.bindings.begin(), ing.bindings.end(), isMainMixin ) )
    {
        return {};
    }
    PROFILE_SCOPE_DESCRIBE( "buildGraph/ruby: base scoping" );
    RubyBaseScope sc = rubyConstantScope( ing );
    rubyScopeMixinReferences( sc, ing );   // parser version 131: mixins first, then the superclass half skips them
    rubyScopeBaseReferences( sc, ing );
    return sc;
}

// The call graph resolves an import over the MERGED index of a multi-root run, with no WsIncludeCtx, so a probe that climbs to the
// top of the labeled path (`src`, the layout fallback's last candidate) can land on another root whose LABEL happens to be `src`.
// The file graph refuses that in joinNormalizeLookup (rule 1); this is the same refusal for the call graph's three Step-A sites: a
// hit outside the importer's own root is a label coincidence, not evidence. `fileRoot` is empty on a single-root run (no-op).
inline std::uint32_t inImporterRoot( const std::vector<std::uint32_t>& fileRoot, std::uint32_t importerFileId, std::uint32_t hit ) noexcept
{
    if( hit == kNoFile || fileRoot.empty() || importerFileId >= fileRoot.size() || hit >= fileRoot.size() )
    {
        return hit;
    }
    return fileRoot[ hit ] == fileRoot[ importerFileId ] ? hit : kNoFile;
}

// C-ROOT-INCLUDE: the include roots a quote `#include "a/b.h"` is probed at once the includer's own directory missed, with no build
// file read: the repo root (Envoy, htop, tmux: the -I every build passes), each `include/` directory beside the includer's
// directory or an ancestor (the shared module-root rule, moduleRootCandidates; C has no module unit), then `src/` at the root.
// Order never decides: the hit must be unique. Each base is a shape a build file in the corpus passes as -I (repo root: Envoy Bazel, htop automake, tmux -iquote;
// `include/`: waybar meson, cpython Modules/_hacl; root `src/`: ninja's fuzzer build); `source/` and `lib/` bound nothing. One tier: unique across the roots or nothing, and an in-tree name that two
// roots both hold is counted in `ambiguousOut` (a dropped edge the verbs disclose), never guessed by probe order.
// THE SEAM — every dependency view (--deps, --arch, Ca/Ce, cycles, --impact importers, the health line) reads these edges. The
// call narrow reads them in ONE place, Rule 3 (rule3IncludeFile), through its own closure (buildPreciseIncludeAdjWithContext's
// `rootNarrowOut`), under CPP-EXTQUAL-VETO's two vetoes: a call qualified by a name the tree never defines (`absl::Span`,
// `std::format` where the tree reopens std only to specialize) takes Rule 3's answer as a via="name" hedge (graph.h
// CppQualifierScopes), and a member call's receiver typing (Rule 2, class identity, the ladder's proof, Graph::importAdj) keeps
// the includer-directory closure, so a typed-receiver member call keeps its existing via="name" hedge. Coupled with neither
// veto, the root edges let Rule 3 bind ~2,060 Envoy call sites more unhedged, about 300 of them wrong (reports/c-root-include.md).
// false restores the decoupled build: no call-narrow rule reads a root edge.
inline constexpr bool kCallNarrowReadsCIncludeRoots = true;

// The include-root DIRECTORIES the tree holds: every directory named `include` or `src` that contains an indexed file, keyed
// the way the file index keys paths (so a labeled multi-root key carries its label). A base the tree does not hold is never
// probed: a compiler cannot resolve through a missing directory, and the lexical join would otherwise turn
// `include/../a.h` (no `include/` anywhere) into `a.h` (review of #524, F2). The repo root needs no entry: it always exists.
using CIncludeBaseDirs = HashMap<std::string, char>;
inline void addCIncludeBaseDirsOf( std::string_view key, CIncludeBaseDirs& out )
{
    for( std::size_t slash = key.find( '/' ); slash != std::string_view::npos; slash = key.find( '/', slash + 1 ) )
    {
        const std::string_view dir  = key.substr( 0, slash );
        const std::size_t      cut  = dir.rfind( '/' );
        const std::string_view last = cut == std::string_view::npos ? dir : dir.substr( cut + 1 );
        if( last == "include" || last == "src" )
        {
            out.try_emplace( std::string( dir ), char( 1 ) );
        }
    }
}

// The probe bases, in the order cIncludeRootBases lists them. The root `src/` base is a KNOB, on (knob census: C-ROOT-SRC-BASE).
// It is the widest net for a bare name, since a miss anywhere in the tree is tried there, and it earned 3 edges in the whole
// measured corpus (ninja's fuzzer build); measure it on a src-layout tree with sub-projects before the table run.
inline constexpr bool kCIncludeRootSrcBase = true;
inline std::vector<std::string> cIncludeRootBases( std::string_view dir )
{
    std::vector<std::string> bases{ std::string() };
    for( std::string& r : moduleRootCandidates( dir, []( std::string_view ) noexcept { return false; }, "include" ) )
    {
        bases.push_back( std::move( r ) );
    }
    if( kCIncludeRootSrcBase )
    {
        bases.emplace_back( "src" );
    }
    return bases;
}

inline std::uint32_t resolveCIncludeRoots( std::string_view dir, std::string_view target, const HashMap<std::string, std::uint32_t>& fileIndex,
                                           const CIncludeBaseDirs& baseDirs, const WsIncludeCtx* ws, std::uint32_t includerFileId,
                                           std::uint64_t* ambiguousOut )
{
    std::uint32_t hit = kNoFile;
    for( const std::string& base : cIncludeRootBases( dir ) )
    {
        if( !base.empty() && !baseDirs.contains( base ) )
        {
            continue;   // F2: a base directory the tree does not hold resolves nothing
        }
        const std::uint32_t f = joinNormalizeLookup( base, target, fileIndex, ws, includerFileId );
        if( f == kNoFile || f == hit )
        {
            continue;   // a miss, or two bases that normalize onto the same file (`include/../a.h` and `src/../a.h`): one root
        }
        if( hit != kNoFile )
        {
            if( ambiguousOut != nullptr )
            {
                ++*ambiguousOut;
            }
            return kNoFile;
        }
        hit = f;
    }
    return hit;
}

// Does the root step apply to this directive? A C/C++ QUOTE include only: never an angle one, never a symbolic record, and
// never a directive from a non-C includer (a Python `import a.b` or a Go import path never probes the C include roots).
inline bool isCQuoteRootProbe( const Include& inc, std::string_view includerPath ) noexcept
{
    const bool quotePath = !( inc.isAngle || inc.isSymbolic || inc.target.empty() );
    return quotePath && includeLangOf( includerPath ) == IncludeLang::CFamily;
}

// The second step for one directive after resolvePreciseInclude missed (kNoFile for anything isCQuoteRootProbe refuses).
inline std::uint32_t resolveCQuoteAtRoots( const Include& inc, std::string_view includerPath, const HashMap<std::string, std::uint32_t>& fileIndex,
                                           const CIncludeBaseDirs& baseDirs, const WsIncludeCtx* ws, std::uint64_t* ambiguousOut )
{
    if( !isCQuoteRootProbe( inc, includerPath ) )
    {
        return kNoFile;
    }
    return resolveCIncludeRoots( includerDir( includerPath ), inc.target, fileIndex, baseDirs, ws, inc.fileId, ambiguousOut );
}

// Resolve ONE #include / import target to a concrete repo fileId by LEXICAL path semantics, dispatched on
// the INCLUDER's language (its file extension). `fileIndex` maps each canonical `ing.files` path → its
// fileId. `crateRootDir`/`hasCrateRoot` carry the Rust crate root (empty/false for non-Rust);
// `moduleIndex` carries the Elixir defmodule index (nullptr for every other language and for callers that
// do not build one — an Elixir target then simply stays unresolved, never guessed). Returns the
// fileId on a UNIQUE precise hit, else kNoFile (unresolved → contributes nothing; NEVER a basename
// fallback, NEVER a guess).
//   * C-family quote `"x.h"` (isAngle==false): resolve relative-to-includer, collapse `.`/`..`, exact hit. The include
//     roots are a second step a caller adds on a miss (resolveCQuoteAtRoots below; the call narrow does not — see the seam).
//   * C-family angle `<x.h>` (isAngle==true): external without a build system ⇒ kNoFile (never matched).
//   * Python / TS / Rust / Bash / Ruby / Lua / Elixir / Dart: their per-language Step-A above (unique-or-degrade; Dart's `package:` form
//     needs the package census, which only the dependency build below passes). `pyWorkspace` carries a
//     uv workspace's member roots, Python's last tier (#998; nullptr for callers that do not build it).
//   * Go: a go.mod `replace` across roots only (§3.2); its package edges come from appendGoPackageEdges instead.
//   * Swift / Other: DEFERRED / no path ⇒ kNoFile (contributes nothing — honest).
inline std::uint32_t resolvePreciseInclude( std::string_view includerPath, std::string_view target, bool isAngle,
                                            const HashMap<std::string, std::uint32_t>& fileIndex,
                                            std::string_view crateRootDir = {}, bool hasCrateRoot = false,
                                            const WsIncludeCtx* ws = nullptr, std::uint32_t includerFileId = kNoFile,
                                            const HashMap<std::string, std::uint32_t>* moduleIndex = nullptr,
                                            const PythonWorkspace* pyWorkspace = nullptr )
{
    if( target.empty() )
    {
        return kNoFile;
    }
    switch( includeLangOf( includerPath ) )
    {
        case IncludeLang::CFamily:
            if( isAngle )
            {
                // Single root: angle → external/unresolvable → contributes nothing (unchanged).
                // Multi-root (§3.1b): an angle/verbatim include probes each OTHER root's file set for an
                // EXACT path match, in TWO written forms — `<label>/<rel>` (the labeled key directly) and
                // `<rel>` (prefixed with each other root's label). Unique-or-degrade across the whole
                // workspace: ≥2 distinct hits ⇒ kNoFile. Never basename, never suffix-matching.
                if( !ws || includerFileId == kNoFile || includerFileId >= ws->fileRoot->size() )
                {
                    return kNoFile;
                }
                const std::uint32_t incRoot = ( *ws->fileRoot )[ includerFileId ];
                const std::string   norm    = lexicalNormalize( target );
                if( norm.empty() )
                {
                    return kNoFile;
                }
                std::uint32_t hit = kNoFile;
                const auto consider = [ & ]( std::uint32_t f )
                {
                    if( f == kNoFile || ( *ws->fileRoot )[f] == incRoot )
                    {
                        return; // other roots only
                    }
                    if( hit == kNoFile )
                    {
                        hit = f;
                    }
                    else if( f != hit )
                    {
                        hit = kNoFile - 1; // ambiguous → degrade
                    }
                };
                if( const auto it = fileIndex.find( norm ); it != fileIndex.end() )
                {
                    consider( it->second ); // `<label>/<rel>` form
                }
                for( std::uint32_t r = 0; r < ws->rootLabels.size(); ++r )                                    // `<rel>` form per other root
                {
                    if( r == incRoot )
                    {
                        continue;
                    }
                    const auto it = fileIndex.find( ws->rootLabels[ r ] + "/" + norm );
                    if( it != fileIndex.end() )
                    {
                        consider( it->second );
                    }
                }
                return ( hit == kNoFile || hit == kNoFile - 1 ) ? kNoFile : hit;
            }
            return joinNormalizeLookup( includerDir( includerPath ), target, fileIndex, ws, includerFileId );
        case IncludeLang::Python: return resolvePythonImport( includerPath, target, fileIndex, ws, includerFileId, pyWorkspace );
        case IncludeLang::Ts:     return resolveTsImport( includerPath, target, fileIndex, ws, includerFileId );
        case IncludeLang::Rust:   return resolveRustImport( includerPath, target, fileIndex, RustSite{ crateRootDir, hasCrateRoot }, ws, includerFileId );
        case IncludeLang::Go:     return resolveGoImport( target, ws, includerFileId );   // cross-root via go.mod replace (§3.2); package edges: appendGoPackageEdges
        case IncludeLang::Bash:   return resolveBashSource(  includerPath, target, fileIndex, ws, includerFileId );
        case IncludeLang::Ruby:   return resolveRubyRequire( includerPath, target, fileIndex, ws, includerFileId );
        case IncludeLang::Lua:    return resolveLuaRequire(  includerPath, target, fileIndex, ws, includerFileId );
        case IncludeLang::Elixir: return resolveElixirModule( target, moduleIndex );
        case IncludeLang::Dart:   return resolveDartImport( includerPath, target, fileIndex, nullptr, ws, includerFileId );   // relative only: the
                                                                                                                         // dependency build passes the package census
        case IncludeLang::Other:  return kNoFile;        // Swift (no path in import) → deferred
    }
    return kNoFile;
}

// PATH-NORM: a memo of the TS/JS Step-A for ONE include-adjacency build. resolveTsImport reads the includer only
// through includerDir(includerPath), so on a single root its answer is a pure function of (directory, specifier)
// and the fixed fileIndex: a directive repeating a pair it has already seen gets the stored answer (a fileId or
// kNoFile; a failed lookup stays failed) instead of 12-16 more probes. On vscode one build resolves 152,121
// relative specifiers over 75,709 distinct pairs. Keys are interned ids, (dirId << 32 | specId), in a flat map:
// the directory id is cached per includer fileId, so a repeat costs one specifier probe and one u64 probe. The
// interned views point into the IngestResult (rootRelPath, Include::target), which outlives the build.
// A workspace (ws != nullptr) is not memoized: its answer also reads the includer's root, so it calls through.
// Only the TS dialect: Rust's `mod x;` reads the includer's file stem and Python reads more than its directory.
class TsImportMemo
{
public:
    explicit TsImportMemo( std::uint32_t fileCount ) : dirOfFile_( fileCount, kNoFile ) {}

    std::uint32_t resolve( std::string_view includerPath, std::string_view target,
                           const HashMap<std::string, std::uint32_t>& fileIndex, const WsIncludeCtx* ws, std::uint32_t includerFileId )
    {
        if( ws != nullptr || includerFileId >= dirOfFile_.size() )
        {
            return resolveTsImport( includerPath, target, fileIndex, ws, includerFileId );
        }
        std::uint32_t& dirId = dirOfFile_[ includerFileId ];
        if( dirId == kNoFile )
        {
            dirId = internId( dirIds_, includerDir( includerPath ) );
        }
        const std::uint64_t key = ( std::uint64_t( dirId ) << 32 ) | internId( specIds_, target );
        if( const auto it = answers_.find( key ); it != answers_.end() )
        {
            return it->second;
        }
        const std::uint32_t to = resolveTsImport( includerPath, target, fileIndex, ws, includerFileId );
        answers_.emplace( key, to );
        return to;
    }

private:
    static std::uint32_t internId( HashMap<std::string_view, std::uint32_t>& ids, std::string_view s )
    {
        return ids.try_emplace( s, std::uint32_t( ids.size() ) ).first->second;
    }

    std::vector<std::uint32_t>                dirOfFile_;   // includer fileId → interned directory id (kNoFile = not yet)
    HashMap<std::string_view, std::uint32_t>  dirIds_;
    HashMap<std::string_view, std::uint32_t>  specIds_;
    HashMap<std::uint64_t, std::uint32_t>     answers_;     // (dirId << 32 | specId) → fileId or kNoFile
};

// Build the PRECISE file→file include adjacency: includer fileId → its resolved-includee fileIds
// (unresolved includes dropped; self-includes dropped). Deterministic: a pure function of ing.includes
// (fixed order) + ing.files.
//   * dedup=true (default, the SameInclude call-graph tier): each per-file list is sorted+deduped, so a
//     downstream binary-search membership test is valid and order-stable regardless of hash iteration.
//   * dedup=false (the `--deps`/cycles/arch file→file graph, via resolveIncludeAdj): one entry per include
//     OCCURRENCE, in ing.includes order — the UN-deduped shape the old basename resolver produced, so the
//     weakest-link cutrefs metric (serialize.h: occurrence count = "how load-bearing is this dependency")
//     and afferent counts stay byte-identical to the pre-precise behavior. Downstream reachability walks
//     (sccCycles/dependencyHealth/dsmPropagationCost) are bitset-based → dedup-safe either way.
//
// One accepted (from,to) edge's contribution to the lazy-pair map — split out of buildPreciseIncludeAdj's
// main loop (kParserVer 72) so the bolted-on branch does not inflate that loop's own complexity. The value is two
// bits, each "EVERY occurrence of this pair so far": kPairLazy (Include::isLazy) and, #995, kPairDeferred
// (Include::isDeferred: a Python import under TYPE_CHECKING or in a function body). A pair starts with its first
// occurrence's bits and each later occurrence ANDs its own in — one top-level (non-lazy) require clears kPairLazy for
// the whole (from,to) pair, since the file provably also depends on the target unconditionally; one runtime import
// clears kPairDeferred the same way.
inline constexpr char kPairLazy     = 1;
inline constexpr char kPairDeferred = 2;
inline void recordLazyPair( HashMap<std::uint64_t, char>& lazyPairs, std::uint32_t from, std::uint32_t to, const Include& inc )
{
    const std::uint64_t key  = ( std::uint64_t( from ) << 32 ) | std::uint64_t( to );
    const char          bits = char( ( inc.isLazy ? kPairLazy : 0 ) | ( inc.isDeferred ? kPairDeferred : 0 ) );
    if( const auto [ it, fresh ] = lazyPairs.try_emplace( key, bits ); !fresh )
    {
        it->second = char( it->second & bits );
    }
}

// ── #220: TS/JS IMPORTS THROUGH A PROJECT'S OWN CONFIG — resolved when the config says where, counted when not ────────
// resolveTsImport leaves every bare (non-relative) specifier unresolved on a single root, and that is the sound
// answer for `react`. It is NOT a sound answer for a specifier the project's own config places in the tree: a
// tsconfig/jsconfig `compilerOptions.paths` alias (`@app/b`), a `baseUrl`-relative path (`lib/util` under
// `"baseUrl": "src"`), or a workspace member's package name (`@acme/lib`). Part 1 counted them so every answer built
// on the file graph could say it was a floor; part 2 (ImportResolver below) RESOLVES them the way TypeScript does, so
// they become real edges, and only what still cannot be resolved is counted.
//
// The order is tsc's (moduleResolution node10/node16/bundler agree on it for these three sources):
//   1. `paths` of the config that owns the importer — the nearest tsconfig.json (else jsconfig.json) walking up from
//      its directory; when that config does not hold the file (`files`/`include`/`exclude`, inherited through
//      `extends`) and names `references` (a solution-style config: create-vite's `files: []`), the referenced projects
//      that hold it, through nested references — two that answer differently are ambiguous. A file no project holds
//      is in a program only by import: every reached project is asked, and those that place it must agree. tsc's matchPatternOrExact picks ONE key: an exact key first, else the wildcard key with the
//      longest prefix. Its targets are tried IN ORDER from `baseUrl` when set, else from the directory of the config
//      that declared `paths`; the first target that names a file wins. A key with two `*` is not a pattern.
//   2. `<baseUrl>/<specifier>`, when no `paths` key matched (a matched key that answers nothing stops here, as in tsc).
//   2b. a `#x` specifier: the `imports` map of the nearest package.json at or above the importer (Node's
//      PACKAGE_IMPORTS_RESOLVE, same key and condition rules as `exports` below); one nothing answers is counted.
//   3. a workspace package: members are the package.json files whose directory a `workspaces` glob (root
//      package.json: an array, or `{ "packages": [...] }`) or a pnpm-workspace.yaml `packages:` glob (block or flow list) admits, relative to
//      the declaring file (`*`, `**`, `!` negation). Only an importer UNDER the declaring directory sees them (it is
//      that directory's node_modules the package manager links them into). The specifier's package name (`@s/n` or
//      `n`) picks the member; two members declaring one name are ambiguous and resolve to neither. Inside the member:
//      `exports` (the `.` entry or a subpath, exact key before the longest-prefix `*` pattern; conditions in the
//      object's own order, `import`/`require` each with and without `node`, plus `default`, all evaluated — two
//      different files is ambiguous; `types` never selected), else `module` then `main`, else the package's `index`. A target spelling
//      the package's EMITTED output (`./dist/index.js`) is mapped back to its source through that package's own
//      tsconfig `outDir` → `rootDir` first (without `rootDir`: its `src/`, then its own directory), then tried as
//      written. That goes beyond tsc, whose tryLoadInputFileForPath maps only the importing program's own output: it is
//      the source-of-truth edge a monorepo means, stated here as a heuristic.
// Each candidate path is probed in tsc's order with the house's unique-or-degrade discipline per tier: the exact
// spelling when it carries an extension, the source a runtime spelling names (`.js` → `.ts`/`.tsx`, kJsRuntimeSource
// Exts), `+.ts`/`+.tsx`; then the declaration (`+.d.ts`) ONLY when no source answered; then `/index.ts`/`/index.tsx`,
// then `/index.d.ts`; across every candidate of a `paths` entry the TypeScript tiers run before the JavaScript one
// (`.js .jsx .mjs .cjs /index.js /index.jsx`), tsc's priority/secondary split. Two files in one tier are ambiguous:
// no edge, counted — never a guess (tsc would prefer `.ts` over `.tsx`; the relative branch refuses, and so does this).
// An edge that lands only on a declaration file is a real dependency but not source; it is counted separately
// (imports_dts=) so the answer says so.
//
// What is COUNTED (imports_unresolved=): a specifier that matched a `paths` key with a NON-EMPTY literal prefix whose
// target stays in the tree, a visible workspace member's name, or any ambiguity above — and still has no edge. A
// catch-all key (`*`) or a baseUrl path that answers nothing is someone else's package and is never counted. A
// bare package that matches none of these (react, lodash/fp, node:fs) is External: no edge, no count, ever. Nor is an
// asset (a stylesheet, an image, a font: isAssetSpecifier) that no indexed file answers — the graph has no node for it;
// a bundler `?query` suffix is dropped before any probe.
//
// `extends` is followed (cycle-safe, depth 16): a RELATIVE base must be a file the crawl indexed; a PACKAGE-form base
// (`@tsconfig/node20/tsconfig.json`, or a package whose package.json `tsconfig` field or tsconfig.json is meant) is
// read from the nearest `node_modules` at or above the config, inside the tree only. A child's key replaces the
// inherited one (tsc's rule). A base that is named but absent is DISCLOSED (tsconfig_unread=) when it could have
// changed an answer: a relative one could supply `paths` or `baseUrl`; a package-form one lives in node_modules, so
// its own `paths`/`baseUrl` could only point back into node_modules — except inherited `paths` under the child's
// own `baseUrl`. A `references` entry the crawl did not index is disclosed the same way when the owning lookup
// needed it (the unread project could hold the importer).
// Only bytes the crawl admitted are read for the project's own configs (ing.files, so --exclude, gitignore and the
// 256 KB .json ceiling apply), through a JSONC reader: a commented-out `// "paths": …` is a comment, never a key (the
// multi-root text scan above reads it as live; this reader must not); a leading UTF-8 BOM is stripped. A config or
// manifest that does not parse, and a tsconfig/jsconfig or workspace root ABOVE the crawl root (looked for up to the git
// top-level, never read), is disclosed in tsconfig_unread=. All of it happens at GRAPH time, from the config bytes on
// disk: no ingested record changes.
namespace tsimport
{
// The JSON subset these three files use: strings, arrays, objects; every other scalar is Kind::Other. Keys keep
// source order; a later duplicate wins at lookup, as in JSON.parse.
struct JsonNode
{
    enum class Kind : std::uint8_t { Other, Str, Arr, Obj };
    Kind                     kind = Kind::Other;
    std::string              str;
    std::vector<std::string> keys;    // Obj
    std::vector<JsonNode>    vals;    // Obj (parallel to keys) or Arr

    const JsonNode* get( std::string_view key ) const noexcept
    {
        // Cursor counts down to 1, index = cursor - 1: the `i-- > 0` idiom wraps the unsigned to SIZE_MAX on EVERY
        // miss, which G1's `-fsanitize=integer` aborts on (train 21's asan editcheckcheck arm (g): a package.json
        // with no `workspaces` key, read by collectWorkspaceMembers, exit 134).
        for( std::size_t cursor = keys.size(); cursor > 0; --cursor )
        {
            if( keys[cursor - 1] == key )
            {
                return &vals[cursor - 1];
            }
        }
        return nullptr;
    }
};

// JSONC (tsc's dialect): `//` and `/* */` comments and trailing commas are accepted. Depth-bounded, so a hostile
// file cannot recurse the stack (the crawl's jsonNestsTooDeep is the ingest-side guard; this is its own).
class JsoncReader
{
public:
    explicit JsoncReader( std::string_view s ) noexcept : s_( s ) {}

    bool parse( JsonNode& out )
    {
        skip();
        return value( out, 0 );
    }

private:
    static constexpr int kMaxDepth = 64;
    std::string_view     s_;
    std::size_t          p_ = 0;

    void skip() noexcept
    {
        while( p_ < s_.size() )
        {
            const char c = s_[p_];
            if( c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v' )
            {
                ++p_;
            }
            else if( c == '/' && p_ + 1 < s_.size() && s_[p_ + 1] == '/' )
            {
                const std::size_t e = s_.find( '\n', p_ );
                p_ = ( e == std::string_view::npos ) ? s_.size() : e + 1;
            }
            else if( c == '/' && p_ + 1 < s_.size() && s_[p_ + 1] == '*' )
            {
                const std::size_t e = s_.find( "*/", p_ + 2 );
                p_ = ( e == std::string_view::npos ) ? s_.size() : e + 2;
            }
            else
            {
                return;
            }
        }
    }

    // A JSON escape's character. \uXXXX reads as '?': no key or path this reader matches spells one.
    static char unescape( char e ) noexcept
    {
        constexpr std::string_view kEscaped = "ntrbfu", kMeant = "\n\t\r\b\f?";   // any other (\" \\ \/) is itself
        const std::size_t          k        = kEscaped.find( e );
        return k == std::string_view::npos ? e : kMeant[k];
    }

    bool string( std::string& out )
    {
        ++p_;   // the opening quote
        while( p_ < s_.size() && s_[p_] != '"' )
        {
            if( s_[p_] != '\\' || p_ + 1 >= s_.size() )
            {
                out.push_back( s_[p_++] );
                continue;
            }
            out.push_back( unescape( s_[p_ + 1] ) );
            p_ += s_[p_ + 1] == 'u' ? 6 : 2;   // an overshoot past the end is the unterminated case below
        }
        if( p_ >= s_.size() )
        {
            return false;
        }
        ++p_;   // the closing quote
        return true;
    }

    // An object member's `"key":`, leaving the reader at its value.
    bool key( JsonNode& n )
    {
        n.keys.emplace_back();
        if( s_[p_] != '"' || !string( n.keys.back() ) )
        {
            return false;
        }
        skip();
        if( p_ >= s_.size() || s_[p_] != ':' )
        {
            return false;
        }
        ++p_;
        skip();
        return true;
    }

    bool members( JsonNode& n, int depth, char close )
    {
        ++p_;   // '{' or '['
        for( ;; )
        {
            skip();
            if( p_ >= s_.size() )
            {
                return false;
            }
            if( s_[p_] == close )
            {
                ++p_;
                return true;   // also the trailing-comma case: `,` then the closer
            }
            if( close == '}' && !key( n ) )
            {
                return false;
            }
            n.vals.emplace_back();
            if( !value( n.vals.back(), depth + 1 ) )
            {
                return false;
            }
            skip();
            if( p_ < s_.size() && s_[p_] == ',' )
            {
                ++p_;
            }
            else if( p_ >= s_.size() || s_[p_] != close )
            {
                return false;
            }
        }
    }

    bool value( JsonNode& n, int depth )
    {
        if( depth > kMaxDepth || p_ >= s_.size() )
        {
            return false;
        }
        const char c = s_[p_];
        if( c == '{' || c == '[' )
        {
            n.kind = ( c == '{' ) ? JsonNode::Kind::Obj : JsonNode::Kind::Arr;
            return members( n, depth, c == '{' ? '}' : ']' );
        }
        if( c == '"' )
        {
            n.kind = JsonNode::Kind::Str;
            return string( n.str );
        }
        const std::size_t b = p_;   // a number, true/false/null: consumed, never read
        while( p_ < s_.size() && s_[p_] != ',' && s_[p_] != '}' && s_[p_] != ']' && s_[p_] != '/'
               && s_[p_] != ' ' && s_[p_] != '\t' && s_[p_] != '\n' && s_[p_] != '\r' )
        {
            ++p_;
        }
        return p_ > b;
    }
};

// `dir` + "/" + `rel`, lexically normalized; a root-level `dir` is the empty string. Empty on an escape.
inline std::string joinRel( std::string_view dir, std::string_view rel )
{
    std::string s( dir );
    if( !s.empty() )
    {
        s.push_back( '/' );
    }
    s.append( rel );
    return lexicalNormalize( s );
}

// Does root-relative `rel` name a file called `name` (at the root or in any directory)?
inline bool fileNamed( std::string_view rel, std::string_view name ) noexcept
{
    return rel.ends_with( name ) && ( rel.size() == name.size() || rel[ rel.size() - name.size() - 1 ] == '/' );
}

// One `paths` key: `prefix*suffix` when wild, else the exact `prefix`. Targets keep their order.
struct PathPattern
{
    std::string              prefix, suffix;
    bool                     wild = false;
    std::vector<std::string> targets;

    bool matches( std::string_view spec ) const noexcept
    {
        if( !wild )
        {
            return spec == prefix;
        }
        return spec.size() >= prefix.size() + suffix.size() && spec.starts_with( prefix ) && spec.ends_with( suffix );
    }
};

// Which files a project holds: tsc's `files`/`include`/`exclude`, each entry joined root-relative against the config
// that declared it; a base's key replaces the one inherited so far, and a child's own key replaces the base's.
struct ProjectFileSet
{
    std::vector<std::string> files, include, exclude;
    bool                     hasFiles = false, hasInclude = false, hasExclude = false;

    void inherit( ProjectFileSet&& base )
    {
        take( base.hasFiles, base.files, hasFiles, files );
        take( base.hasInclude, base.include, hasInclude, include );
        take( base.hasExclude, base.exclude, hasExclude, exclude );
    }

    static void take( bool baseHas, std::vector<std::string>& baseSet, bool& has, std::vector<std::string>& set )
    {
        if( baseHas )
        {
            set = std::move( baseSet );
            has = true;
        }
    }

    // Does the project hold root-relative `file`? tsc's rule: a `files` entry names it, or an `include` pattern matches
    // it (the default `**/*` under `projectDir` only when neither key is declared) and no `exclude` pattern does.
    bool holds( std::string_view file, std::string_view projectDir ) const;
};

// The effective alias view of one config after its `extends` chain.
struct AliasScope
{
    std::shared_ptr<const std::vector<PathPattern>> paths;   // shared: every config extending one base holds its table
    std::string              pathsDir;   // the directory of the config that declared `paths`
    std::string              baseDir;    // `baseUrl`, resolved against the config that declared it
    std::string              outDir;     // part 2: `outDir`/`rootDir`, each resolved against its declaring config — a
    std::string              rootDir;    //   workspace package's emitted entry maps back to its source through them
    bool                     hasPaths   = false;
    bool                     hasBaseUrl = false;
    bool                     hasOutDir  = false;
    bool                     hasRootDir = false;
    bool                     unreadRelativeBase = false;   // a relative `extends` the crawl did not index
    bool                     unreadPackageBase  = false;   // a package-form `extends` not installed in the tree
    ProjectFileSet           fileSet;                      // which files the project holds (inherited through extends)
    // `references` belongs to the config itself and is never inherited: the root-relative paths of the configs it
    // names that the crawl indexed.
    std::string              projectDir;                   // the owning config's own directory (the default `include`)
    std::vector<std::string> references;
    bool                     unreadReference = false;      // a `references` entry the crawl did not index

    // What a base in the `extends` chain contributes: each key the base declared replaces the one inherited so far.
    void inherit( AliasScope&& base )
    {
        if( base.hasPaths )
        {
            paths    = std::move( base.paths );
            pathsDir = std::move( base.pathsDir );
            hasPaths = true;
        }
        if( base.hasBaseUrl )
        {
            baseDir    = std::move( base.baseDir );
            hasBaseUrl = true;
        }
        if( base.hasOutDir )
        {
            outDir    = std::move( base.outDir );
            hasOutDir = true;
        }
        if( base.hasRootDir )
        {
            rootDir    = std::move( base.rootDir );
            hasRootDir = true;
        }
        unreadRelativeBase = unreadRelativeBase || base.unreadRelativeBase;
        unreadPackageBase  = unreadPackageBase || base.unreadPackageBase;
        fileSet.inherit( std::move( base.fileSet ) );
    }

    bool holds( std::string_view file ) const { return fileSet.holds( file, projectDir ); }

    // Could a base that was named but not read have changed what this scope resolves? A relative one could have
    // supplied `paths` or `baseUrl`. A package-form one sits in node_modules, so its own `paths`/`baseUrl` resolve
    // there; only its `paths` read under THIS chain's `baseUrl` could reach the tree.
    bool unreadMatters() const noexcept
    {
        return ( unreadRelativeBase && !( hasPaths && hasBaseUrl ) ) || ( unreadPackageBase && !hasPaths && hasBaseUrl );
    }
};

// A `paths` object's entries, in source order.
inline std::vector<PathPattern> readPathPatterns( const JsonNode& ps )
{
    std::vector<PathPattern> out;
    for( std::size_t i = 0; i < ps.keys.size(); ++i )
    {
        PathPattern       pp;
        const std::string& key  = ps.keys[i];
        const std::size_t  star = key.find( '*' );
        pp.wild   = star != std::string::npos;
        pp.prefix = pp.wild ? key.substr( 0, star ) : key;
        pp.suffix = pp.wild ? key.substr( star + 1 ) : std::string();
        for( const JsonNode& t : ps.vals[i].vals )   // an Arr's items; any other kind has none
        {
            if( t.kind == JsonNode::Kind::Str )
            {
                pp.targets.push_back( t.str );
            }
        }
        // a repeated key keeps its first position and its LAST value, as JSON.parse does
        const auto same = std::find_if( out.begin(), out.end(), [ & ]( const PathPattern& q )
                                        { return q.wild == pp.wild && q.prefix == pp.prefix && q.suffix == pp.suffix; } );
        if( same != out.end() )
        {
            same->targets = std::move( pp.targets );
            continue;
        }
        out.push_back( std::move( pp ) );
    }
    return out;
}

// A config's own `compilerOptions.baseUrl` / `.paths` / `.outDir` / `.rootDir`, over what it inherited (`dir` = the
// config's directory).
inline void applyCompilerOptions( const JsonNode& root, const std::string& dir, AliasScope& out )
{
    const JsonNode* co = root.get( "compilerOptions" );
    if( co == nullptr || co->kind != JsonNode::Kind::Obj )
    {
        return;
    }
    if( const JsonNode* bu = co->get( "baseUrl" ); bu != nullptr && bu->kind == JsonNode::Kind::Str )
    {
        out.baseDir    = joinRel( dir, bu->str );
        out.hasBaseUrl = true;
    }
    if( const JsonNode* ps = co->get( "paths" ); ps != nullptr && ps->kind == JsonNode::Kind::Obj )
    {
        out.paths    = std::make_shared<const std::vector<PathPattern>>( readPathPatterns( *ps ) );   // a child's paths REPLACES the inherited one (tsc)
        out.pathsDir = dir;
        out.hasPaths = true;
    }
    if( const JsonNode* od = co->get( "outDir" ); od != nullptr && od->kind == JsonNode::Kind::Str )
    {
        out.outDir    = joinRel( dir, od->str );
        out.hasOutDir = true;
    }
    if( const JsonNode* rd = co->get( "rootDir" ); rd != nullptr && rd->kind == JsonNode::Kind::Str )
    {
        out.rootDir    = joinRel( dir, rd->str );
        out.hasRootDir = true;
    }
}

// A whole glob (`packages/*`, `apps/**`, `libs/*-core`) against a directory's segments; `**` spans zero or more
// segments, and within one segment arch.h's wildcardMatch applies (a segment holds no '/').
inline bool globPath( std::span<const std::string_view> patIn, std::span<const std::string_view> path )
{
    // A run of `**` means what one does, and matching is a table over (pattern index, path index), filled from the
    // ends: O(|pattern| x |path|), where trying every split per `**` was C(n + k, k) — a config or workspace glob of
    // a dozen `**` over a deep directory hung every graph build (test/fuzz/readers/seeds/resolvecfg/*bomb).
    std::vector<std::string_view> pat;
    pat.reserve( patIn.size() );
    for( const std::string_view seg : patIn )
    {
        if( !( seg == "**" && !pat.empty() && pat.back() == "**" ) )
        {
            pat.push_back( seg );
        }
    }
    const std::size_t P = pat.size(), S = path.size(), W = S + 1;
    std::vector<char> m( ( P + 1 ) * W, 0 );   // m[i*W + j]: pattern suffix i matches path suffix j
    m[ P * W + S ] = 1;
    for( std::size_t ic = P; ic > 0; --ic )   // cursors, not `i-- > 0` (see JsonNode::get): no unsigned wrap at exit
    {
        const std::size_t i = ic - 1;
        for( std::size_t jc = W; jc > 0; --jc )
        {
            const std::size_t j = jc - 1;
            const bool more = j < S;
            m[ i * W + j ] = pat[i] == "**" ? char( m[ ( i + 1 ) * W + j ] || ( more && m[ i * W + j + 1 ] ) )
                                           : char( more && m[ ( i + 1 ) * W + j + 1 ] && wildcardMatch( path[j], pat[i] ) );
        }
    }
    return m[0] != 0;
}

// One `include`/`exclude` pattern against a root-relative file. A pattern whose last segment holds neither `*` nor
// `.` names a directory, so it matches every file below it (tsc); otherwise `**` spans segments and `*` stays in one.
inline bool projectPatternMatches( std::string_view pattern, std::string_view file, bool isDir = false )
{
    std::vector<std::string_view>       pat  = splitSegments( pattern );
    const std::vector<std::string_view> segs = splitSegments( file );
    if( isDir || pat.empty() || pat.back().find_first_of( "*." ) == std::string_view::npos )
    {
        pat.emplace_back( "**" );   // a directory (the empty pattern is the crawl root)
    }
    return globPath( pat, segs );
}

inline bool ProjectFileSet::holds( std::string_view file, std::string_view projectDir ) const
{
    if( hasFiles && std::find( files.begin(), files.end(), file ) != files.end() )
    {
        return true;
    }
    const auto any = [ & ]( const std::vector<std::string>& ps )
    { return std::any_of( ps.begin(), ps.end(), [ & ]( const std::string& p ) { return projectPatternMatches( p, file ); } ); };
    const bool included = hasInclude ? any( include ) : ( !hasFiles && projectPatternMatches( projectDir, file, /*isDir=*/true ) );
    return included && !( hasExclude && any( exclude ) );
}

// One `files`/`include`/`exclude` array, each entry joined root-relative against `dir`; an entry that climbs above the
// crawl root is dropped. A key that is not an array leaves the inherited set alone.
inline void readProjectPatterns( const JsonNode* n, const std::string& dir, std::vector<std::string>& set, bool& has )
{
    if( n == nullptr || n->kind != JsonNode::Kind::Arr )
    {
        return;
    }
    set.clear();
    has = true;
    for( const JsonNode& e : n->vals )
    {
        // joined with a trailing `/x` so that `.` at the crawl root (the empty path) stays apart from an escape
        const std::string at = e.kind == JsonNode::Kind::Str && !e.str.empty() ? joinRel( dir, e.str + "/x" ) : std::string();
        if( !at.empty() )
        {
            set.push_back( at.substr( 0, at.size() > 1 ? at.size() - 2 : 0 ) );
        }
    }
}

// A config's own `files`/`include`/`exclude` (each a string array; an entry that climbs above the root is dropped).
inline void applyProjectFiles( const JsonNode& root, const std::string& dir, AliasScope& out )
{
    readProjectPatterns( root.get( "files" ), dir, out.fileSet.files, out.fileSet.hasFiles );
    readProjectPatterns( root.get( "include" ), dir, out.fileSet.include, out.fileSet.hasInclude );
    readProjectPatterns( root.get( "exclude" ), dir, out.fileSet.exclude, out.fileSet.hasExclude );
}

// A config's `extends` specifiers, in order (a string, or an array of them), relative and package-form alike.
inline std::vector<std::string_view> extendsSpecs( const JsonNode& root )
{
    std::vector<std::string_view> out;
    const JsonNode* ext = root.get( "extends" );
    if( ext == nullptr )
    {
        return out;
    }
    const auto take = [ & ]( const JsonNode& e )
    {
        if( e.kind == JsonNode::Kind::Str && !e.str.empty() )
        {
            out.push_back( e.str );
        }
    };
    if( ext->kind == JsonNode::Kind::Arr )
    {
        for( const JsonNode& e : ext->vals )
        {
            take( e );
        }
    }
    else
    {
        take( *ext );
    }
    return out;
}

// One workspace declaration: the declaring file's directory and its globs, in order (a later `!glob` excludes).
struct WorkspaceDecl
{
    std::string              dir;
    std::vector<std::string> globs;
    bool                     pnpm = false;   // pnpm-workspace.yaml: pnpm links a member only through `workspace:`

    bool admits( std::string_view memberDir ) const
    {
        if( !dir.empty() && !( memberDir.size() > dir.size() && memberDir.starts_with( dir ) && memberDir[ dir.size() ] == '/' ) )
        {
            return false;   // not under the declaring file's directory
        }
        const std::vector<std::string_view> segs = splitSegments( dir.empty() ? memberDir : memberDir.substr( dir.size() + 1 ) );
        bool                                in   = false;
        for( const std::string& g : globs )   // a later `!glob` excludes; a later positive glob re-admits
        {
            if( g.empty() )
            {
                continue;   // both producers drop empties today; an empty glob admits nothing and has no front()
            }
            const bool        neg  = g.front() == '!';
            const std::string norm = lexicalNormalize( std::string_view( g ).substr( neg ? 1 : 0 ) );   // `./packages/*`
            if( globPath( splitSegments( norm ), segs ) )
            {
                in = !neg;
            }
        }
        return in;
    }
};

// A UTF-8 byte-order mark: editors on Windows write one; every JSON/YAML reader of these files strips it.
inline constexpr std::string_view kUtf8Bom = "\xEF\xBB\xBF";

// One YAML list item as a glob — trimmed, surrounding quotes (either style) dropped — appended unless empty.
inline void appendYamlGlob( std::string_view item, std::vector<std::string>& out )
{
    if( const std::string_view g = namesplit::stripQuotePair( trimWs( item ) ); !g.empty() )
    {
        out.emplace_back( g );
    }
}

// pnpm-workspace.yaml's `packages:` key — the one key read — as a block list (`- 'glob'` items under it) or a flow
// list (`packages: ['a/*', "b/*"]`, which may span lines up to its `]`). An item holding a `,` or `]` inside quotes
// is not a glob pnpm documents and is split at it (an under-count, never a false member). One line at a time.
class PnpmGlobReader
{
public:
    std::vector<std::string> globs;

    void step( std::string_view line )   // a trimmed, non-empty, comment-free line
    {
        EXPECTS( !line.empty() );
        if( at_ == At::Flow )
        {
            flow_.append( "," ).append( line );
        }
        else if( line.starts_with( "packages:" ) || ( at_ == At::Block && line.front() == '[' ) )   // the flow list on its key's line, or the next
        {
            openKey( line.front() == '[' ? line : trimWs( line.substr( 9 ) ) );
        }
        else if( at_ == At::Block && line.front() == '-' )
        {
            appendYamlGlob( line.substr( 1 ), globs );
        }
        else
        {
            at_ = At::Other;   // any other key ends the block
        }
        closeFlow();
    }

private:
    enum class At : std::uint8_t { Other, Block, Flow };
    At          at_ = At::Other;
    std::string flow_;   // a flow list's text so far, after its `[`

    void openKey( std::string_view rest )
    {
        at_ = rest.empty() ? At::Block : ( rest.front() == '[' ? At::Flow : At::Other );
        flow_.assign( at_ == At::Flow ? rest.substr( 1 ) : std::string_view() );
    }

    void closeFlow()
    {
        if( at_ != At::Flow || flow_.find( ']' ) == std::string::npos )
        {
            return;
        }
        for( const std::string_view item : splitSegments( std::string_view( flow_ ).substr( 0, flow_.find( ']' ) ), ',' ) )
        {
            appendYamlGlob( item, globs );
        }
        at_ = At::Other;
    }
};

inline std::vector<std::string> pnpmWorkspaceGlobs( std::string_view y )
{
    if( y.starts_with( kUtf8Bom ) )
    {
        y.remove_prefix( kUtf8Bom.size() );
    }
    PnpmGlobReader reader;
    for( std::string_view line : splitSegments( y, '\n' ) )
    {
        line = trimWs( line.substr( 0, line.find( " #" ) ) );
        if( !line.empty() && line.front() != '#' )
        {
            reader.step( line );
        }
    }
    return std::move( reader.globs );
}

inline std::vector<std::string> globList( const JsonNode* ws );

// The package.json `workspaces` globs (an array, or yarn's `{ "packages": [...] }`); empty when it declares none.
inline std::vector<std::string> packageJsonWorkspaceGlobs( const JsonNode& pj )
{
    return globList( pj.get( "workspaces" ) );
}

// A glob list: an array of strings, or an object's `packages` array (yarn's `{ "packages": [...] }`). Empty items drop.
inline std::vector<std::string> globList( const JsonNode* ws )
{
    std::vector<std::string> out;
    if( ws != nullptr && ws->kind == JsonNode::Kind::Obj )
    {
        ws = ws->get( "packages" );
    }
    if( ws != nullptr && ws->kind == JsonNode::Kind::Arr )
    {
        for( const JsonNode& g : ws->vals )
        {
            if( g.kind == JsonNode::Kind::Str && !g.str.empty() )
            {
                out.push_back( g.str );
            }
        }
    }
    return out;
}

// Inside the crawl root (joinRel refuses an escape) and not under node_modules, which the crawl never enters.
inline bool inTreeTarget( const std::string& at )
{
    const std::vector<std::string_view> segs = splitSegments( at );
    return !segs.empty() && std::find( segs.begin(), segs.end(), std::string_view( "node_modules" ) ) == segs.end();
}

// A path whose last segment carries a '.' (`x.ts`, `Foo.vue`, `api.client`): the one shape whose exact spelling is
// probed before an extension is appended.
inline bool lastSegmentHasDot( std::string_view p ) noexcept
{
    const std::size_t slash = p.rfind( '/' );
    return p.substr( slash == std::string_view::npos ? 0 : slash + 1 ).find( '.' ) != std::string_view::npos;
}

// A declaration file: an edge to it is an edge to types, not to source.
inline bool isDeclarationFile( std::string_view p ) noexcept
{
    return p.ends_with( ".d.ts" ) || p.ends_with( ".d.mts" ) || p.ends_with( ".d.cts" );
}

// A specifier whose last segment names a non-code asset by its extension (a stylesheet, an image, a font, media, a
// data or markup file, wasm), matched case-insensitively. Such an import names no module of the import graph: when
// the crawl indexed the file, the exact-spelling probe draws its edge like a relative import's; when no indexed file
// answers, the graph has no node it could have reached, so it is never counted as an in-repo import that drew no
// edge (ImportResolver::resolve). `.vue`/`.svelte` components are code, so they are not on the list.
inline bool isAssetSpecifier( std::string_view spec ) noexcept
{
    static constexpr std::string_view kAssetExts[] = {
        "css", "scss", "sass", "less", "styl", "pcss",                                           // stylesheets
        "svg", "png", "jpg", "jpeg", "gif", "webp", "avif", "ico", "bmp",                        // images
        "woff", "woff2", "ttf", "otf", "eot",                                                    // fonts
        "mp4", "webm", "mp3", "wav", "ogg",                                                      // media
        "json", "yaml", "yml", "toml", "csv", "txt", "md", "html", "xml", "graphql", "gql", "wasm" };
    const std::size_t      slash = spec.rfind( '/' );
    const std::string_view last  = spec.substr( slash == std::string_view::npos ? 0 : slash + 1 );
    const std::size_t      dot   = last.rfind( '.' );
    if( dot == std::string_view::npos || last.size() - dot - 1 > 8 )
    {
        return false;
    }
    char              lower[8] = {};
    const std::size_t n        = last.size() - dot - 1;
    for( std::size_t i = 0; i < n; ++i )
    {
        const char c = last[ dot + 1 + i ];
        lower[i]     = ( c >= 'A' && c <= 'Z' ) ? char( c - 'A' + 'a' ) : c;
    }
    const std::string_view ext( lower, n );
    return std::find( std::begin( kAssetExts ), std::end( kAssetExts ), ext ) != std::end( kAssetExts );
}

// npm's split of a bare specifier: the package name (`@scope/name`, else the first segment) and the rest as an
// `exports` key (`.` or `./sub`). The name is empty for a scope alone (`@scope`).
inline std::pair<std::string_view, std::string> splitPackageSpecifier( std::string_view spec )
{
    std::size_t cut = spec.find( '/' );
    if( spec.starts_with( '@' ) )
    {
        if( cut == std::string_view::npos )
        {
            return { {}, {} };
        }
        cut = spec.find( '/', cut + 1 );
    }
    if( cut == std::string_view::npos )
    {
        return { spec, "." };
    }
    return { spec.substr( 0, cut ), "." + std::string( spec.substr( cut ) ) };
}

// What one specifier came to. External: not this tree's (no edge, no count). Resolved / Declaration: an edge, to
// source / to a declaration file only. InRepoUnresolved: the config places it in the tree, yet no unique file answers.
enum class Verdict : std::uint8_t { External, Resolved, Declaration, InRepoUnresolved };
struct Outcome
{
    std::uint32_t file      = kNoFile;
    Verdict       verdict   = Verdict::External;
    bool          ambiguous = false;   // two indexed files answered one probe tier (never downgraded as an asset)

    bool decided() const noexcept { return verdict != Verdict::External; }
};

// Node's resolvePackageTarget over one `exports` value: Found fills `out`; Null is an explicit null (the subpath is
// not exported, stop); Missing lets the enclosing array or object try its next entry. An object's keys are read in
// its own order and only the active `conds` are entered, so `types` (never active here) is skipped.
enum class ExportsHit : std::uint8_t { Missing, Null, Found };
inline ExportsHit exportsTarget( const JsonNode& n, std::span<const std::string_view> conds, std::string& out, int depth = 0 )
{
    if( depth > 16 || n.kind == JsonNode::Kind::Other )
    {
        return depth > 16 ? ExportsHit::Missing : ExportsHit::Null;
    }
    if( n.kind == JsonNode::Kind::Str )
    {
        out = n.str;
        return ExportsHit::Found;
    }
    for( std::size_t i = 0; i < n.vals.size(); ++i )   // an array's items in order, or an object's active conditions
    {
        if( n.kind == JsonNode::Kind::Obj && std::find( conds.begin(), conds.end(), n.keys[i] ) == conds.end() )
        {
            continue;
        }
        const ExportsHit h = exportsTarget( n.vals[i], conds, out, depth + 1 );
        if( h == ExportsHit::Null || ( h == ExportsHit::Found && ( n.kind == JsonNode::Kind::Obj || out.starts_with( "./" ) ) ) )
        {
            return h;   // an array skips an invalid (non-`./`) target and tries the next one
        }
    }
    return ExportsHit::Missing;
}

// The `exports` entry a subpath selects (Node's PACKAGE_EXPORTS_RESOLVE): the whole value when it is not a subpath map
// (only `.` is exported then), else the exact key, else the one-`*` key with the longest prefix (the longer key on a
// tie) whose capture is non-empty; `capture` receives what the `*` matched.
inline const JsonNode* patternMapEntry( const JsonNode& ex, const std::string& sub, std::string& capture );
inline const JsonNode* exportsEntry( const JsonNode& ex, const std::string& sub, std::string& capture )
{
    if( ex.kind != JsonNode::Kind::Obj || ex.keys.empty() || !ex.keys.front().starts_with( '.' ) )
    {
        return sub == "." ? &ex : nullptr;
    }
    return patternMapEntry( ex, sub, capture );
}

// Node's PATTERN_KEY_COMPARE over one subpath map (an `exports` subpath object, or `imports`): the exact key, else
// the one-`*` key with the longest prefix whose capture is non-empty.
inline const JsonNode* patternMapEntry( const JsonNode& ex, const std::string& sub, std::string& capture )
{
    if( ex.kind != JsonNode::Kind::Obj )
    {
        return nullptr;
    }
    if( const JsonNode* exact = ex.get( sub ) )
    {
        return exact;
    }
    const JsonNode*   best    = nullptr;
    const std::string* bestKey = nullptr;
    for( std::size_t i = 0; i < ex.keys.size(); ++i )
    {
        const std::string& key  = ex.keys[i];
        const std::size_t  star = key.find( '*' );
        if( star == std::string::npos || key.find( '*', star + 1 ) != std::string::npos || sub.size() < key.size()
            || !sub.starts_with( std::string_view( key ).substr( 0, star ) ) || !sub.ends_with( std::string_view( key ).substr( star + 1 ) ) )
        {
            continue;
        }
        const std::size_t bestStar = bestKey != nullptr ? bestKey->find( '*' ) : 0;
        if( best == nullptr || star > bestStar || ( star == bestStar && key.size() > bestKey->size() ) )
        {
            best    = &ex.vals[i];
            bestKey = &key;
            capture = sub.substr( star, sub.size() - key.size() + 1 );
        }
    }
    return best;
}

// A config or manifest's bytes as a JSON object; false for an empty read, a parse failure or a non-object root.
inline bool parseJsonObject( const std::string& bytes, JsonNode& out )
{
    std::string_view text( bytes );
    if( text.starts_with( kUtf8Bom ) )
    {
        text.remove_prefix( kUtf8Bom.size() );   // tsc, node, npm and pnpm all strip it
    }
    if( text.empty() )
    {
        return false;
    }
    JsoncReader reader( text );
    return reader.parse( out ) && out.kind == JsonNode::Kind::Obj;
}


// Which project configs own one importer (ConfigScopes::ownersFor): scope indices, sorted; `byImport` when no
// referenced project holds the file by `files`/`include`, so each reached project is only a candidate.
struct ConfigOwners
{
    std::vector<int> scopes;
    bool             byImport = false;
};

// The project configs that own importers: one AliasScope per tsconfig/jsconfig read (its `extends` chain folded in),
// the directory → nearest-config memo, `references` ownership, and the configs whose unread base or reference could
// have changed an answer (tsconfig_unread=). ImportResolver asks it; it never resolves a specifier itself.
class ConfigScopes
{
public:
    ConfigScopes( const IngestResult& ing, const HashMap<std::string, std::uint32_t>& fileIndex ) : ing_( ing ), fileIndex_( fileIndex ) {}

    const AliasScope& scope( int si ) const
    {
        EXPECTS( si >= 0 && std::size_t( si ) < scopes_.size() );
        return scopes_[ std::size_t( si ) ];
    }

    // Record scope `si`'s config when an unread base could have changed what it resolves.
    void noteUnreadIfMatters( int si )
    {
        if( scope( si ).unreadMatters() )
        {
            unreadConfigs_.emplace( scopeConfig_[ std::size_t( si ) ], 1 );
        }
    }

    std::uint64_t unreadCount() const noexcept { return unreadConfigs_.size(); }

    // A config or manifest that could declare aliases or packages and was not read (unparseable, above the root).
    void noteUnread( const std::string& path ) { unreadConfigs_.emplace( path, 1 ); }

    // Configs ABOVE the crawl root (`ripwire pkg/src` inside a monorepo) are not read: tsc would find a tsconfig.json
    // or jsconfig.json there, and a package manager a workspace root. Walked once, from the crawl root's realpath up
    // to the enclosing git top-level (never past it; no walk outside a git work tree, where no bound exists). Each
    // found file is disclosed (tsconfig_unread=) the first time an answer could depend on it: a tsconfig when an
    // importer has no in-tree config, a workspace root when a bare specifier finds no member here.
    void noteAncestorTsconfigs() { noteAll( ancestors().tsconfigs ); }
    void noteAncestorWorkspaces() { noteAll( ancestors().workspaces ); }

    // The workspace members by name (ImportResolver's table), so a member can serve as a package-form `extends` base.
    void setMemberDirs( const HashMap<std::string, std::string>* memberDirs ) noexcept { memberDirs_ = memberDirs; }

    // The configs that own `importer`: the nearest one (scopeForDir), unless it does not hold the file and names
    // `references` (a solution-style tsconfig.json such as create-vite's `files: []` beside tsconfig.app.json and
    // tsconfig.node.json). Then every referenced project that holds it, searched through nested references. When none
    // holds it by `files`/`include`, the file is in a program only because a held file imports it (tsc compiles it
    // there with that program's aliases), so `byImport` asks every referenced project and the solution config, and
    // ImportResolver::resolveOwned keeps the answer the projects that resolve it agree on. -1 alone = no config above
    // it. Sorted, so the answer is order-free.
    ConfigOwners ownersFor( std::string_view importer, const std::string& dir )
    {
        std::string key( importer );
        if( const auto it = owners_.find( key ); it != owners_.end() )
        {
            return it->second;
        }
        ConfigOwners out;
        const int    c = scopeForDir( dir );
        if( c >= 0 && ( !scopes_[ std::size_t( c ) ].references.empty() || scopes_[ std::size_t( c ) ].unreadReference ) && !scopes_[ std::size_t( c ) ].holds( importer ) )
        {
            std::vector<int> seen{ c };
            collectOwners( c, importer, out.scopes, seen );
            if( scopes_[ std::size_t( c ) ].unreadReference )
            {
                unreadConfigs_.emplace( scopeConfig_[ std::size_t( c ) ], 1 );   // an unread project could hold it too
            }
            out.byImport = out.scopes.empty();
            if( out.byImport )
            {
                out.scopes = std::move( seen );   // every project the search reached, the solution config included
            }
        }
        if( out.scopes.empty() )
        {
            out.scopes.push_back( c );
        }
        rw::sortutil::sortUnique( out.scopes );
        ENSURES( !out.scopes.empty() );
        owners_.emplace( std::move( key ), out );
        return out;
    }

    // The config that owns `dir`: the nearest tsconfig.json, else jsconfig.json, walking up to the crawl root.
    int scopeForDir( const std::string& dir )
    {
        if( const auto it = dirScope_.find( dir ); it != dirScope_.end() )
        {
            return it->second;
        }
        int r = -1;
        for( const std::string_view name : { std::string_view( "tsconfig.json" ), std::string_view( "jsconfig.json" ) } )
        {
            if( const std::uint32_t cfg = joinNormalizeLookup( dir, name, fileIndex_ ); cfg != kNoFile )
            {
                r = scopeForConfig( joinRel( dir, name ), diskPath( ing_, cfg ) );
                break;
            }
        }
        if( r < 0 && !dir.empty() )
        {
            r = scopeForDir( std::string( includerDir( dir ) ) );
        }
        dirScope_.emplace( dir, r );
        return r;
    }

private:
    void collectOwners( int c, std::string_view importer, std::vector<int>& owners, std::vector<int>& seen )
    {
        const std::vector<std::string> refs = scopes_[ std::size_t( c ) ].references;   // a copy: scopeForConfig grows scopes_
        for( const std::string& ref : refs )
        {
            const auto it = fileIndex_.find( ref );
            if( it == fileIndex_.end() )
            {
                continue;
            }
            const int r = scopeForConfig( ref, diskPath( ing_, it->second ) );
            if( std::find( seen.begin(), seen.end(), r ) != seen.end() || seen.size() >= 32 )
            {
                continue;   // a reference cycle, or a chain past any real layout
            }
            seen.push_back( r );
            if( scopes_[ std::size_t( r ) ].unreadReference )
            {
                unreadConfigs_.emplace( scopeConfig_[ std::size_t( r ) ], 1 );   // a nested unread project could hold it
            }
            if( scopes_[ std::size_t( r ) ].holds( importer ) )
            {
                owners.push_back( r );
            }
            else if( !scopes_[ std::size_t( r ) ].references.empty() )
            {
                collectOwners( r, importer, owners, seen );
            }
        }
    }

    int scopeForConfig( const std::string& rel, const std::string& disk )
    {
        if( const auto it = cfgScope_.find( rel ); it != cfgScope_.end() )
        {
            return it->second;
        }
        std::vector<std::string> chain;
        AliasScope               s = loadChain( rel, disk, chain );
        scopes_.push_back( std::move( s ) );
        scopeConfig_.push_back( rel );
        const int idx = int( scopes_.size() - 1 );
        cfgScope_.emplace( rel, idx );
        return idx;
    }

    // One config and what it extends, bases first so the child's own keys win; with an `extends` array the LAST base
    // that declares a key wins. `chain` is the path taken so far: a revisit stops there, and the depth is bounded.
    AliasScope loadChain( const std::string& rel, const std::string& disk, std::vector<std::string>& chain )
    {
        AliasScope out;
        JsonNode   root;
        if( chain.size() >= 16 || std::find( chain.begin(), chain.end(), rel ) != chain.end() )
        {
            return out;
        }
        const bool asBase = !chain.empty();   // a base's folded scope is the same for every config that extends it
        if( const auto it = asBase ? baseScopes_.find( rel ) : baseScopes_.end(); it != baseScopes_.end() )
        {
            return it->second;
        }
        if( !parseJsonObject( readConfigBytes( disk ), root ) )
        {
            // A config that does not parse (not tsc's JSONC, or empty) was not read: whatever aliases it declares are
            // unknown, so it is disclosed like an unread base (tsconfig_unread=), never read as "declares none".
            ( inTreeTarget( rel ) ? out.unreadRelativeBase : out.unreadPackageBase ) = true;
            return out;
        }
        chain.push_back( rel );
        for( const std::string_view b : extendsSpecs( root ) )
        {
            if( const std::optional<BaseLoc> at = locateBase( rel, disk, b, out ) )
            {
                out.inherit( loadChain( at->rel, at->disk, chain ) );
            }
        }
        const std::string dir( includerDir( rel ) );
        applyCompilerOptions( root, dir, out );
        applyProjectFiles( root, dir, out );
        if( chain.size() == 1 )   // the owning config itself: its directory and its `references` (never inherited)
        {
            out.projectDir = dir;
            readReferences( root, dir, out );
        }
        chain.pop_back();
        if( asBase )
        {
            baseScopes_.emplace( rel, out );   // one parse per base, not one per child (an Nx base holds every lib's key)
        }
        return out;
    }

    // `references: [{ "path": … }]`: a config file, or a directory holding tsconfig.json, relative to the config.
    // Only an indexed config is read (the crawl's rules apply, as to `extends`); any other is flagged, never guessed.
    void readReferences( const JsonNode& root, const std::string& dir, AliasScope& out ) const
    {
        const JsonNode* refs = root.get( "references" );
        if( refs == nullptr || refs->kind != JsonNode::Kind::Arr )
        {
            return;
        }
        for( const JsonNode& r : refs->vals )
        {
            const JsonNode* path = r.kind == JsonNode::Kind::Obj ? r.get( "path" ) : nullptr;
            if( path == nullptr || path->kind != JsonNode::Kind::Str || path->str.empty() )
            {
                continue;
            }
            const std::string at  = joinRel( dir, path->str );
            const std::string cfg = at.ends_with( ".json" ) ? at : joinRel( at, "tsconfig.json" );
            if( !cfg.empty() && fileIndex_.contains( cfg ) )
            {
                out.references.push_back( cfg );
            }
            else
            {
                out.unreadReference = true;
            }
        }
    }

    // Where a base config lives: its root-relative spelling and the path its bytes are read from.
    struct BaseLoc
    {
        std::string rel, disk;
    };

    // Where an `extends` names its base: (relative) the indexed file, with or without `.json` — or, for a config that
    // was itself read from node_modules, the file beside it on disk; (package form) the nearest `node_modules` at or
    // above the config, inside the tree: `<pkg>/<subpath>[.json]`, else the package.json `tsconfig` field, else
    // `tsconfig.json`. A base that is not there is flagged on `out`, never guessed at.
    std::optional<BaseLoc> locateBase( const std::string& rel, const std::string& disk, std::string_view b, AliasScope& out ) const
    {
        const bool inPackage = !inTreeTarget( rel );
        const bool relative  = b.starts_with( "./" ) || b.starts_with( "../" );
        std::optional<BaseLoc> at = relative ? locateRelativeBase( rel, disk, b, inPackage ) : locatePackageBase( rel, disk, b );
        if( !at )
        {
            ( relative && !inPackage ? out.unreadRelativeBase : out.unreadPackageBase ) = true;
        }
        return at;
    }

    // An in-tree member package as an `extends` base: the subpath (with or without `.json`), else its package.json
    // `tsconfig` field, else `tsconfig.json` — the first the crawl indexed.
    std::optional<BaseLoc> probeMemberDir( const std::string& memberDir, const std::string& sub ) const
    {
        const std::vector<std::string> tries = configTries( sub, [ & ]
        {
            const auto pjIt = fileIndex_.find( joinRel( memberDir, "package.json" ) );
            return pjIt != fileIndex_.end() ? readConfigBytes( diskPath( ing_, pjIt->second ) ) : std::string();
        } );
        for( const std::string& t : tries )
        {
            const std::string r = joinRel( memberDir, t );
            if( const auto it = r.empty() ? fileIndex_.end() : fileIndex_.find( r ); it != fileIndex_.end() )
            {
                return BaseLoc{ r, diskPath( ing_, it->second ) };
            }
        }
        return std::nullopt;
    }

    // What a package-form `extends` names inside the package, in order: the subpath (with or without `.json`), else the
    // package.json `tsconfig` field (`manifest` reads its bytes, only then), else `tsconfig.json`.
    template <class ReadManifest>
    static std::vector<std::string> configTries( const std::string& sub, ReadManifest&& manifest )
    {
        if( sub != "." )
        {
            return { sub.substr( 2 ), sub.substr( 2 ) + ".json" };
        }
        std::vector<std::string> tries;
        JsonNode                 pj;
        if( const JsonNode* t = parseJsonObject( manifest(), pj ) ? pj.get( "tsconfig" ) : nullptr; t != nullptr && t->kind == JsonNode::Kind::Str && !t->str.empty() )
        {
            tries.push_back( t->str );
        }
        tries.push_back( "tsconfig.json" );
        return tries;
    }

    static std::string diskDirOf( const std::string& disk )
    {
        return includerDir( disk ).empty() ? std::string( "." ) : std::string( includerDir( disk ) );
    }

    std::optional<BaseLoc> locateRelativeBase( const std::string& rel, const std::string& disk, std::string_view b, bool inPackage ) const
    {
        const std::string dir( includerDir( rel ) );
        for( const std::string& cand : { std::string( b ), std::string( b ) + ".json" } )
        {
            const std::string r = joinRel( dir, cand );
            if( r.empty() )
            {
                continue;
            }
            if( const auto it = inPackage ? fileIndex_.end() : fileIndex_.find( r ); it != fileIndex_.end() )
            {
                return BaseLoc{ r, diskPath( ing_, it->second ) };
            }
            if( std::string d = diskDirOf( disk ) + "/" + cand; inPackage && !readConfigBytes( d ).empty() )
            {
                return BaseLoc{ r, std::move( d ) };
            }
        }
        return std::nullopt;
    }

    // The package-form base: `node_modules/<name>` in the config's directory, then each directory above it.
    std::optional<BaseLoc> locatePackageBase( const std::string& rel, const std::string& disk, std::string_view b ) const
    {
        const auto [ name, sub ] = splitPackageSpecifier( b );
        if( name.empty() || b.starts_with( '/' ) )
        {
            return std::nullopt;
        }
        // A workspace member IS the package the link in node_modules points at (tsc reads it through the realpath),
        // installed or not: read it in the tree, where its own `paths` resolve.
        if( const auto m = memberDirs_ != nullptr ? memberDirs_->find( std::string( name ) ) : HashMap<std::string, std::string>::const_iterator{};
            memberDirs_ != nullptr && m != memberDirs_->end() && m->second != "\x1f" )
        {
            return probeMemberDir( m->second, sub );
        }
        const std::string diskDir = diskDirOf( disk );
        std::string       relDir( includerDir( rel ) ), up;
        for( ;; )
        {
            const std::string nmRel = joinRel( relDir, "node_modules/" + std::string( name ) );
            if( std::optional<BaseLoc> at = probePackageDir( nmRel, diskDir + up + "/node_modules/" + std::string( name ), sub ) )
            {
                return at;
            }
            if( relDir.empty() )
            {
                return std::nullopt;
            }
            relDir = std::string( includerDir( relDir ) );
            up += "/..";
        }
    }

    // One installed package directory: the subpath (with or without `.json`), else its package.json `tsconfig` field,
    // else `tsconfig.json`; the first that has bytes on disk.
    static std::optional<BaseLoc> probePackageDir( const std::string& nmRel, const std::string& nmDisk, const std::string& sub )
    {
        const std::vector<std::string> tries = configTries( sub, [ & ] { return readConfigBytes( nmDisk + "/package.json" ); } );
        for( const std::string& t : tries )
        {
            std::string d = nmDisk + "/" + t;
            if( std::string r = joinRel( nmRel, t ); !nmRel.empty() && !r.empty() && !readConfigBytes( d ).empty() )
            {
                return BaseLoc{ std::move( r ), std::move( d ) };
            }
        }
        return std::nullopt;
    }

    struct AncestorConfigs
    {
        std::vector<std::string> tsconfigs, workspaces;
    };

    void noteAll( const std::vector<std::string>& paths )
    {
        for( const std::string& p : paths )
        {
            unreadConfigs_.emplace( p, 1 );
        }
    }

    const AncestorConfigs& ancestors()
    {
        return sharedOnce( ancestors_, [ & ] { return findAncestorConfigs( ing_.crawlRoot ); } );
    }

    static bool hasEntry( const std::string& dir, std::string_view name )
    {
        const std::string at = dir + std::string( name );
        os::stat_t        st;
        return depwatch::noted( depwatch::Seam::StatExists, at, os::stat( at.c_str(), &st ) == 0 );
    }

    // The directories strictly above `crawlRoot`, nearest first, up to and including the git top-level; empty when the
    // root IS the top-level or no git work tree bounds the walk.
    static std::vector<std::string> dirsAboveToGitTop( const std::string& crawlRoot )
    {
        char buf[ PATH_MAX ];
        if( crawlRoot.empty() || os::realpath( crawlRoot.c_str(), buf ) == nullptr )
        {
            return {};   // a multi-root merge reads each root's config itself (§3.2); an unresolvable root has no parent
        }
        std::vector<std::string> above;
        std::string              d = buf;
        while( !hasEntry( d, "/.git" ) && d.size() > 1 )
        {
            const std::size_t cut = d.rfind( '/' );
            if( cut == std::string::npos )
            {
                return {};
            }
            d = cut == 0 ? std::string( "/" ) : d.substr( 0, cut );
            above.push_back( d );
        }
        return !above.empty() && hasEntry( above.back(), "/.git" ) ? above : std::vector<std::string>{};
    }

    static AncestorConfigs findAncestorConfigs( const std::string& crawlRoot )
    {
        AncestorConfigs out;
        for( const std::string& d : dirsAboveToGitTop( crawlRoot ) )
        {
            for( const std::string_view name : { std::string_view( "/tsconfig.json" ), std::string_view( "/jsconfig.json" ) } )
            {
                if( hasEntry( d, name ) )
                {
                    out.tsconfigs.push_back( d + std::string( name ) );
                }
            }
            JsonNode pj;
            if( hasEntry( d, "/pnpm-workspace.yaml" ) || hasEntry( d, "/lerna.json" ) || hasEntry( d, "/rush.json" )
                || ( parseJsonObject( readConfigBytes( d + "/package.json" ), pj ) && !packageJsonWorkspaceGlobs( pj ).empty() ) )
            {
                out.workspaces.push_back( d );
            }
        }
        return out;
    }

    const IngestResult&                        ing_;
    const HashMap<std::string, std::uint32_t>& fileIndex_;
    std::optional<AncestorConfigs>             ancestors_;
    HashMap<std::string, int>                  dirScope_;       // directory → index into scopes_, -1 = no config above it
    HashMap<std::string, int>                  cfgScope_;       // config path → index into scopes_
    std::vector<AliasScope>                    scopes_;
    std::vector<std::string>                   scopeConfig_;    // scopes_[i]'s config path
    HashMap<std::string, char>                 unreadConfigs_;
    HashMap<std::string, ConfigOwners>         owners_;         // importer path → its owning scopes (ownersFor)
    HashMap<std::string, AliasScope>           baseScopes_;     // base config path → its folded scope (loadChain)
    const HashMap<std::string, std::string>*   memberDirs_ = nullptr;   // workspace member name → its dir ("\x1f" = two)
};

// The resolver. One per adjacency build that met a bare TS/JS specifier its relative branch could not place; every
// memo lives here, and nothing in it depends on the order specifiers are asked in.
class ImportResolver
{
public:
    ImportResolver( const IngestResult& ing, const HashMap<std::string, std::uint32_t>& fileIndex )
        : ing_( ing ), fileIndex_( fileIndex ), configs_( ing, fileIndex )
    {
        collectWorkspaceMembers();
    }

    // `importer` is the importing file's normalized root-relative path, `spec` a bare specifier it wrote. A bundler's
    // `?query` suffix (`logo.svg?react`, `a.css?inline`) is not part of the path: the file it names is probed.
    Outcome resolve( std::string_view importer, std::string_view spec )
    {
        if( spec.find( ':' ) != std::string_view::npos )
        {
            return {};   // node:fs, https://…, data:… — a scheme, never a path in this tree
        }
        spec = spec.substr( 0, spec.find( '?' ) );
        const std::string      dir( includerDir( importer ) );
        const ConfigOwners owners = configs_.ownersFor( importer, dir );
        std::string        key    = dir + '\x1f' + std::string( spec ) + ( owners.byImport ? "\x1fi" : "" );
        for( const int si : owners.scopes )   // the owning configs are part of the question when `references` chose them
        {
            key += '\x1f';
            key += std::to_string( si );
        }
        if( const auto it = memo_.find( key ); it != memo_.end() )
        {
            return it->second;
        }
        Outcome o = spec.empty() ? Outcome{} : resolveOwned( dir, owners, spec );
        if( o.verdict == Verdict::InRepoUnresolved && !o.ambiguous && isAssetSpecifier( spec ) )
        {
            o = {};   // an asset no indexed file answers: the graph has no node for it (isAssetSpecifier)
        }
        ENSURES( ( o.file != kNoFile ) == ( o.verdict == Verdict::Resolved || o.verdict == Verdict::Declaration ),
                 "an edge exactly when the verdict names a file" );
        memo_.emplace( std::move( key ), o );
        return o;
    }

    // How many configs that own an importer name an `extends` base or a `references` entry that was not read and could
    // have changed an answer.
    std::uint64_t extendsUnread() const noexcept { return configs_.unreadCount(); }

    // BRIEF-6: does a package.json at or above `importer` declare the package `spec` names as a dependency fetched from outside
    // the tree (any version spec but `workspace:`, `file:`, `link:` or `portal:`)? Node then loads it from a node_modules
    // directory, never from a path of this tree — evidence a module-vocabulary segment of the same spelling (a `test/vitest/`
    // directory beside `import { it } from "vitest"`) cannot outweigh. Asked only after resolve() placed nothing.
    bool declaresOutsideDependency( std::string_view importer, std::string_view spec )
    {
        const std::string_view name = splitPackageSpecifier( spec ).first;
        if( name.empty() )
        {
            return false;
        }
        std::string dir( includerDir( importer ) );
        for( int pi = nearestPackage( dir ); pi >= 0; )
        {
            const auto& [ pkgDir, pj ] = scopePackages_[ std::size_t( pi ) ];
            for( const std::string_view field : { "dependencies", "devDependencies", "peerDependencies", "optionalDependencies" } )
            {
                const JsonNode* deps = pj.get( field );
                const JsonNode* ver  = deps != nullptr ? deps->get( name ) : nullptr;
                if( ver != nullptr && ver->kind == JsonNode::Kind::Str && !ver->str.starts_with( "workspace:" ) && !ver->str.starts_with( "file:" )
                    && !ver->str.starts_with( "link:" ) && !ver->str.starts_with( "portal:" ) )
                {
                    return true;
                }
            }
            if( pkgDir.empty() )
            {
                break;   // the root's own package.json was the last scope
            }
            dir = std::string( includerDir( pkgDir ) );
            pi  = nearestPackage( dir );
        }
        return false;
    }

private:
    struct Member
    {
        std::string              dir;
        std::size_t              manifest = 0;   // index into manifests_
        std::vector<std::string> declDirs;       // the directories of the workspace declarations that admit it
        bool                     pnpmOnly = false;   // admitted only by pnpm-workspace.yaml globs
    };
    struct Hit
    {
        std::uint32_t file      = kNoFile;
        bool          ambiguous = false;
    };

    const IngestResult&                             ing_;
    const HashMap<std::string, std::uint32_t>&      fileIndex_;
    std::vector<JsonNode>                           manifests_;
    std::vector<Member>                             members_;
    HashMap<std::string, std::vector<std::size_t>>  membersByName_;
    HashMap<std::string, std::string>               memberDirByName_;   // name → its member's dir, "\x1f" when two share it
    ConfigScopes                                    configs_;
    HashMap<std::string, Outcome>                   memo_;
    std::vector<std::pair<std::string, JsonNode>>   scopePackages_;  // (directory, package.json) — `imports` scopes
    HashMap<std::string, int>                       dirPackage_;     // directory → index into scopePackages_, -1 = none

    // Several owning projects (a file two `references` include) answer as one only when they agree: the edit a user
    // makes compiles under each, and the record cannot say which build the reader means. By import only, the file
    // compiles in whichever program imports it, and only a program that RESOLVES the specifier can be that program:
    // the files those programs name must agree (else ambiguous); none resolving is counted if any placed it here.
    Outcome resolveOwned( const std::string& dir, const ConfigOwners& owners, std::string_view spec )
    {
        EXPECTS( !owners.scopes.empty() );
        Outcome agreed;
        bool    first = true, placed = false;
        for( const int si : owners.scopes )
        {
            const Outcome o = resolveUncached( dir, si, spec );
            if( owners.byImport && o.file == kNoFile )
            {
                placed = placed || o.decided();
                continue;
            }
            if( !first && ( o.verdict != agreed.verdict || o.file != agreed.file ) )
            {
                return { kNoFile, Verdict::InRepoUnresolved };
            }
            agreed = o;
            first  = false;
        }
        return first && placed ? Outcome{ kNoFile, Verdict::InRepoUnresolved } : agreed;
    }

    Outcome resolveUncached( const std::string& dir, const int si, std::string_view spec )
    {
        bool inRepo = false;   // a literal `paths` key placed it in the tree, whatever answers below
        if( si < 0 )
        {
            configs_.noteAncestorTsconfigs();   // no config in the tree owns it: one above the crawl root could
        }
        if( si >= 0 )
        {
            configs_.noteUnreadIfMatters( si );
            bool matched = false;
            if( const Outcome o = throughPaths( configs_.scope( si ), spec, inRepo, matched ); o.decided() )
            {
                return o;
            }
            if( const AliasScope& sc = configs_.scope( si ); sc.hasBaseUrl && !matched )
            {
                if( const Outcome o = probeInOrder( candidateAt( sc.baseDir, spec ) ); o.decided() )
                {
                    return o;
                }
            }
        }
        if( spec.starts_with( '#' ) )
        {
            return throughImports( dir, spec );   // a package-internal import: never another package's name
        }
        if( const Outcome o = throughSelfName( dir, spec ); o.decided() )
        {
            return o;
        }
        if( const Outcome o = throughWorkspace( dir, spec ); o.decided() )
        {
            return o;
        }
        if( !inRepo && !cannotBeRegistryName( spec ) )
        {
            configs_.noteAncestorWorkspaces();   // a workspace declared above the crawl root could own this name
            return {};
        }
        return { kNoFile, Verdict::InRepoUnresolved };
    }

    // `@/x` (an empty npm scope) and `~…` are not names a registry can publish: only a bundler or tsconfig alias
    // gives them meaning, so one nothing here answers names this tree and is counted.
    static bool cannotBeRegistryName( std::string_view spec ) noexcept { return spec.starts_with( "@/" ) || spec.starts_with( '~' ); }

    // Node's self-reference: a package imports itself by its own name through its own `exports` (the nearest
    // package.json at or above the importer). Without `exports` the name goes to node_modules like any other.
    Outcome throughSelfName( const std::string& dir, std::string_view spec )
    {
        const int pi = nearestPackage( dir );
        if( pi < 0 )
        {
            return {};
        }
        const auto& [ pkgDir, pj ] = scopePackages_[ std::size_t( pi ) ];
        const auto [ name, sub ]   = splitPackageSpecifier( spec );
        const JsonNode* own        = pj.get( "name" );
        const JsonNode* ex         = pj.get( "exports" );
        if( name.empty() || own == nullptr || own->kind != JsonNode::Kind::Str || own->str != name || ex == nullptr || ex->kind == JsonNode::Kind::Other )
        {
            return {};
        }
        const Outcome o = throughExports( pkgDir, *ex, sub );
        return o.decided() ? o : Outcome{ kNoFile, Verdict::InRepoUnresolved };
    }

    // Node's PACKAGE_IMPORTS_RESOLVE: `#x` through the `imports` map of the nearest package.json at or above the
    // importer (its package scope). A `#` specifier names nothing outside that package, so one that no in-tree file
    // answers — no package.json, no `imports`, no key, or a target that is not here — is counted, never external.
    Outcome throughImports( const std::string& dir, std::string_view spec )
    {
        const int pi = nearestPackage( dir );
        if( pi >= 0 )
        {
            const auto& [ pkgDir, pj ] = scopePackages_[ std::size_t( pi ) ];
            std::string     capture;
            const JsonNode* imports = pj.get( "imports" );
            const JsonNode* entry   = imports != nullptr ? patternMapEntry( *imports, std::string( spec ), capture ) : nullptr;
            if( const Outcome o = entry != nullptr ? resolveConditional( pkgDir, *entry, capture, /*bareIsPackage=*/true ) : Outcome{}; o.decided() )
            {
                return o;
            }
        }
        return { kNoFile, Verdict::InRepoUnresolved };
    }

    // The package scope of `dir`: the nearest indexed package.json at or above it that parses (-1 = none), memoized.
    int nearestPackage( const std::string& dir )
    {
        if( const auto it = dirPackage_.find( dir ); it != dirPackage_.end() )
        {
            return it->second;
        }
        int      r = -1;
        JsonNode pj;
        if( const std::uint32_t f = joinNormalizeLookup( dir, "package.json", fileIndex_ ); f != kNoFile && parseJsonObject( readConfigBytes( diskPath( ing_, f ) ), pj ) )
        {
            scopePackages_.emplace_back( dir, std::move( pj ) );
            r = int( scopePackages_.size() - 1 );
        }
        else if( !dir.empty() )
        {
            r = nearestPackage( std::string( includerDir( dir ) ) );
        }
        dirPackage_.emplace( dir, r );
        return r;
    }

    static std::vector<std::string> candidateAt( std::string_view base, std::string_view rel )
    {
        std::string at = joinRel( base, rel );
        return inTreeTarget( at ) ? std::vector<std::string>{ std::move( at ) } : std::vector<std::string>{};
    }

    // tsc's matchPatternOrExact: an exact key, else the wildcard key with the longest prefix (the first on a tie).
    static const PathPattern* bestPathsKey( const std::vector<PathPattern>& paths, std::string_view spec )
    {
        const PathPattern* best = nullptr;
        for( const PathPattern& pp : paths )
        {
            if( !pp.wild && pp.prefix == spec )
            {
                return &pp;
            }
            if( pp.wild && pp.suffix.find( '*' ) == std::string::npos && pp.matches( spec ) && ( best == nullptr || pp.prefix.size() > best->prefix.size() ) )
            {
                best = &pp;
            }
        }
        return best;
    }

    // Rule 1: the one `paths` key tsc would pick, its targets in order. A literal key (non-empty prefix, or exact)
    // with a target that stays in the tree places the specifier here even when no target answers (`inRepo`); a
    // catch-all matches every package there is, so only an answer from it means anything.
    // tsc stops at a matched key even when no target answers (`matched`): `baseUrl` is never tried after it, only the
    // package steps (tryLoadModuleUsingOptionalResolutionSettings returns the failed match).
    Outcome throughPaths( const AliasScope& sc, std::string_view spec, bool& inRepo, bool& matched ) const
    {
        const PathPattern* pp = sc.hasPaths && sc.paths ? bestPathsKey( *sc.paths, spec ) : nullptr;
        matched               = pp != nullptr;
        if( pp == nullptr )
        {
            return {};
        }
        const std::string_view base    = sc.hasBaseUrl ? std::string_view( sc.baseDir ) : std::string_view( sc.pathsDir );
        const std::string_view capture = pp->wild ? spec.substr( pp->prefix.size(), spec.size() - pp->prefix.size() - pp->suffix.size() ) : std::string_view();
        std::vector<std::string> cands;
        for( const std::string& t : pp->targets )
        {
            const std::size_t star = t.find( '*' );
            // tsc substitutes only a non-empty capture of a wildcard key; an exact key's `*`, or an empty capture
            // (`@/` against `@/*`), leaves the target verbatim, so its literal `*` names no file
            const bool        subst = star != std::string::npos && pp->wild && !capture.empty();
            const std::string sub   = subst ? t.substr( 0, star ) + std::string( capture ) + t.substr( star + 1 ) : t;
            for( std::string& at : candidateAt( base, sub ) )
            {
                cands.push_back( std::move( at ) );
            }
        }
        inRepo = inRepo || ( ( !pp->prefix.empty() || !pp->wild ) && !cands.empty() );
        return probeInOrder( cands );
    }

    // One probe tier, unique-or-degrade: the one indexed file among `cands`, or ambiguous when two answer.
    Hit tier( const std::vector<std::string>& cands ) const
    {
        Hit h;
        for( const std::string& c : cands )
        {
            const auto it = fileIndex_.find( c );
            if( it == fileIndex_.end() )
            {
                continue;
            }
            h.ambiguous = h.ambiguous || ( h.file != kNoFile && h.file != it->second );
            h.file      = it->second;
        }
        return h;
    }

    Outcome decide( const Hit& h ) const
    {
        if( h.ambiguous )
        {
            return { kNoFile, Verdict::InRepoUnresolved, true };
        }
        if( h.file == kNoFile )
        {
            return {};
        }
        return { h.file, isDeclarationFile( rootRelPath( ing_, h.file ) ) ? Verdict::Declaration : Verdict::Resolved };
    }

    // The first tier that answers decides — a source beats its declaration outright, and an ambiguous tier stops.
    Outcome firstTier( std::initializer_list<std::vector<std::string>> tiers ) const
    {
        for( const std::vector<std::string>& t : tiers )
        {
            if( const Outcome o = decide( tier( t ) ); o.decided() )
            {
                return o;
            }
        }
        return {};
    }

    // The source a runtime spelling names (`x.js` → `x.ts`/`x.tsx`) and its declaration, appended to the two tiers.
    static void runtimeAlternates( const std::string& c, std::vector<std::string>& sources, std::vector<std::string>& decls )
    {
        if( const JsRuntimeSourceExt* rt = jsRuntimeSourceExtOf( c ) )
        {
            const std::string stem = c.substr( 0, c.size() - rt->runtime.size() );
            for( const std::string_view s : rt->sources )
            {
                if( !s.empty() )
                {
                    sources.push_back( stem + std::string( s ) );
                }
            }
            decls.push_back( stem + std::string( rt->decl ) );
        }
    }

    // One module path `c`, tsc's order: the file (the exact spelling when it has an extension, a runtime spelling's
    // source, `+.ts`/`+.tsx`), its declaration, the directory's index, the index's declaration. `js` asks the
    // JavaScript tier instead, which tsc tries only after every candidate's TypeScript tiers came up empty.
    Outcome probeModule( const std::string& c, bool js ) const
    {
        if( js )
        {
            return decide( tier( { c + ".js", c + ".jsx", c + ".mjs", c + ".cjs", c + "/index.js", c + "/index.jsx" } ) );
        }
        std::vector<std::string> sources, decls;
        if( lastSegmentHasDot( c ) )
        {
            sources.push_back( c );
        }
        runtimeAlternates( c, sources, decls );
        sources.push_back( c + ".ts" );
        sources.push_back( c + ".tsx" );
        decls.push_back( c + ".d.ts" );
        return firstTier( { sources, decls, { c + "/index.ts", c + "/index.tsx" }, { c + "/index.d.ts" } } );
    }

    // Several candidates in order (a `paths` entry's targets): every candidate's TypeScript tiers, then every
    // candidate's JavaScript tier; the first candidate that answers wins.
    Outcome probeInOrder( const std::vector<std::string>& cands ) const
    {
        for( const bool js : { false, true } )
        {
            for( const std::string& c : cands )
            {
                if( const Outcome o = probeModule( c, js ); o.decided() )
                {
                    return o;
                }
            }
        }
        return {};
    }

    // An `exports` target names a FILE: its exact spelling or the source a runtime spelling names, then that
    // spelling's declaration. No extension is appended and no index is read (Node's rule for exports).
    Outcome probeTarget( const std::string& c ) const
    {
        std::vector<std::string> sources{ c }, decls;
        runtimeAlternates( c, sources, decls );
        return firstTier( { sources, decls } );
    }

    // After tsc's tryLoadInputFileForPath (see the header: applied to the target package's own config): an entry
    // inside the package's `outDir` names the file its `rootDir` compiles there. Both come from the config that owns
    // the package directory.
    // Without `rootDir`, tsc infers the common directory of the program's sources; the two it lands on in practice
    // are the config's `src/` and the config's own directory, tried in that order (each probe is unique-or-degrade).
    std::vector<std::string> sourcesOfEmitted( const std::string& pkgDir, const std::string& at )
    {
        const int si = configs_.scopeForDir( pkgDir );
        if( si < 0 )
        {
            return {};
        }
        const AliasScope& sc = configs_.scope( si );
        if( !sc.hasOutDir || sc.outDir.empty() || at.size() <= sc.outDir.size() || !at.starts_with( sc.outDir ) || at[ sc.outDir.size() ] != '/' )
        {
            return {};
        }
        const std::string_view   frag = std::string_view( at ).substr( sc.outDir.size() + 1 );
        std::vector<std::string> out;
        for( const std::string& root : sc.hasRootDir ? std::vector<std::string>{ sc.rootDir } : std::vector<std::string>{ joinRel( sc.projectDir, "src" ), sc.projectDir } )
        {
            if( root != sc.outDir )
            {
                out.push_back( joinRel( root, frag ) );
            }
        }
        return out;
    }

    // A path the package names (an `exports` target, `module`/`main`, a subpath): inside the package only. Its source
    // through outDir → rootDir first, then as written; `exact` for an `exports` target, module probing otherwise.
    Outcome resolveEntry( const std::string& pkgDir, std::string_view rel, bool exact )
    {
        const std::string at = joinRel( pkgDir, rel );
        if( !inTreeTarget( at ) || !( pkgDir.empty() || at == pkgDir || ( at.starts_with( pkgDir ) && at[ pkgDir.size() ] == '/' ) ) )
        {
            return {};
        }
        std::vector<std::string> cands;
        for( std::string& src : sourcesOfEmitted( pkgDir, at ) )
        {
            if( !src.empty() )
            {
                cands.push_back( std::move( src ) );
            }
        }
        cands.push_back( at );
        if( !exact )
        {
            return probeInOrder( cands );
        }
        for( const std::string& c : cands )
        {
            if( const Outcome o = probeTarget( c ); o.decided() )
            {
                return o;
            }
        }
        return {};
    }

    // `exports`: the entry the subpath selects, resolved under every condition set (resolveConditional).
    Outcome throughExports( const std::string& pkgDir, const JsonNode& ex, const std::string& sub )
    {
        std::string     capture;
        const JsonNode* entry = exportsEntry( ex, sub, capture );
        return entry == nullptr ? Outcome{} : resolveConditional( pkgDir, *entry, capture, /*bareIsPackage=*/false );
    }

    // One `exports`/`imports` entry under each condition set a consumer of this tree could run: ESM and CJS, each
    // with and without Node's `node` condition (node16/nodenext enter it; a bundler does not). `types` is never
    // entered. Two sets naming different files is ambiguous — the directive's syntax and the consumer's resolution
    // mode would choose, and the record keeps neither — so it is counted; a set that names nothing here defers.
    // `bareIsPackage` (`imports` only): a target that is not `./…` names a package, resolved as a workspace import.
    // Node substitutes every `*` of a pattern target with what the key's `*` matched.
    static void substituteCapture( std::string& t, const std::string& capture )
    {
        for( std::size_t star = t.find( '*' ); !capture.empty() && star != std::string::npos; star = t.find( '*', star + capture.size() ) )
        {
            t.replace( star, 1, capture );
        }
    }

    Outcome resolveConditional( const std::string& pkgDir, const JsonNode& entry, const std::string& capture, bool bareIsPackage )
    {
        static constexpr std::string_view kImportConds[]      = { "import", "default" };
        static constexpr std::string_view kRequireConds[]     = { "require", "default" };
        static constexpr std::string_view kNodeImportConds[]  = { "node", "import", "default" };
        static constexpr std::string_view kNodeRequireConds[] = { "node", "require", "default" };
        Outcome                           agreed;
        for( const std::span<const std::string_view> conds : { std::span<const std::string_view>( kImportConds ), std::span<const std::string_view>( kRequireConds ),
                                                               std::span<const std::string_view>( kNodeImportConds ), std::span<const std::string_view>( kNodeRequireConds ) } )
        {
            std::string t;
            if( exportsTarget( entry, conds, t ) != ExportsHit::Found || ( !bareIsPackage && !t.starts_with( "./" ) ) )
            {
                continue;
            }
            substituteCapture( t, capture );
            const Outcome o = t.starts_with( "./" ) ? resolveEntry( pkgDir, std::string_view( t ).substr( 2 ), /*exact=*/true ) : throughWorkspace( pkgDir, t );
            if( o.verdict == Verdict::InRepoUnresolved || ( o.decided() && agreed.decided() && o.file != agreed.file ) )
            {
                return { kNoFile, Verdict::InRepoUnresolved };
            }
            agreed = o.decided() ? o : agreed;
        }
        return agreed;
    }

    // Inside a member: `exports` when it declares one, else `module` then `main` (or the subpath under the package),
    // else its `index`.
    Outcome resolvePackage( const Member& m, const std::string& sub )
    {
        const JsonNode& pj = manifests_[ m.manifest ];
        if( const JsonNode* ex = pj.get( "exports" ); ex != nullptr && ex->kind != JsonNode::Kind::Other )
        {
            return throughExports( m.dir, *ex, sub );
        }
        if( sub != "." )
        {
            return resolveEntry( m.dir, std::string_view( sub ).substr( 2 ), /*exact=*/false );
        }
        for( const std::string_view field : { std::string_view( "module" ), std::string_view( "main" ) } )
        {
            const JsonNode* v = pj.get( field );
            if( v != nullptr && v->kind == JsonNode::Kind::Str && !v->str.empty() )
            {
                if( const Outcome o = resolveEntry( m.dir, v->str, /*exact=*/false ); o.decided() )
                {
                    return o;
                }
            }
        }
        return resolveEntry( m.dir, "index", /*exact=*/false );
    }

    static bool visibleFrom( const Member& m, const std::string& dir )
    {
        return std::any_of( m.declDirs.begin(), m.declDirs.end(), [ & ]( const std::string& d )
                            { return d.empty() || dir == d || ( dir.starts_with( d ) && dir[ d.size() ] == '/' ); } );
    }

    // Rule 3: the member the package name picks, among those the importer can see. Two members declaring one name
    // resolve to neither; a member that answers nothing is still this tree's, so it is counted.
    Outcome throughWorkspace( const std::string& dir, std::string_view spec )
    {
        const auto [ name, sub ] = splitPackageSpecifier( spec );
        const auto it            = name.empty() ? membersByName_.end() : membersByName_.find( std::string( name ) );
        if( it == membersByName_.end() )
        {
            return {};
        }
        const Member* only = nullptr;
        for( const std::size_t m : it->second )
        {
            if( !visibleFrom( members_[ m ], dir ) )
            {
                continue;
            }
            if( only != nullptr && only->dir != members_[ m ].dir )
            {
                return { kNoFile, Verdict::InRepoUnresolved };
            }
            only = &members_[ m ];
        }
        if( only == nullptr )
        {
            return {};
        }
        if( only->pnpmOnly && declaresRegistrySpec( dir, name ) )
        {
            return { kNoFile, Verdict::InRepoUnresolved };   // pnpm links it only through `workspace:`; this may be the registry copy
        }
        const Outcome o = resolvePackage( *only, sub );
        return o.decided() ? o : Outcome{ kNoFile, Verdict::InRepoUnresolved };
    }

    // Does the importer's own package.json depend on `name` with a spec other than `workspace:…` (a registry range)?
    bool declaresRegistrySpec( const std::string& dir, std::string_view name )
    {
        const int pi = nearestPackage( dir );
        if( pi < 0 )
        {
            return false;
        }
        const JsonNode& pj = scopePackages_[ std::size_t( pi ) ].second;
        for( const std::string_view field : { "dependencies", "devDependencies", "peerDependencies", "optionalDependencies" } )
        {
            const JsonNode* deps = pj.get( field );
            const JsonNode* spec = deps != nullptr ? deps->get( name ) : nullptr;
            if( spec != nullptr && spec->kind == JsonNode::Kind::Str && !spec->str.starts_with( "workspace:" ) )
            {
                return true;
            }
        }
        return false;
    }

    // Every indexed package.json whose directory a workspace glob admits, with its name and the declarations that
    // admit it. Files are visited in ing.files order (sorted), so member order — and every answer — is deterministic.
    void collectWorkspaceMembers()
    {
        std::vector<WorkspaceDecl>                    decls;
        std::vector<std::pair<std::string, JsonNode>> manifests;   // (directory, parsed package.json)
        std::vector<std::pair<std::string, bool>>     unparsed;    // (path, its bytes name "workspaces")
        for( std::uint32_t f = 0; f < ing_.files.size(); ++f )
        {
            const std::string rel = lexicalNormalize( rootRelPath( ing_, f ) );
            const std::string dir( includerDir( rel ) );
            JsonNode          pj;
            if( fileNamed( rel, "pnpm-workspace.yaml" ) )
            {
                decls.push_back( { dir, pnpmWorkspaceGlobs( readConfigBytes( diskPath( ing_, f ) ) ), /*pnpm=*/true } );
            }
            else if( fileNamed( rel, "lerna.json" ) || fileNamed( rel, "rush.json" ) )
            {
                addToolDecl( rel, dir, readConfigBytes( diskPath( ing_, f ) ), decls );
            }
            else if( fileNamed( rel, "package.json" ) )
            {
                const std::string bytes = readConfigBytes( diskPath( ing_, f ) );
                if( !parseJsonObject( bytes, pj ) )
                {
                    unparsed.emplace_back( rel, bytes.find( "\"workspaces\"" ) != std::string::npos );
                    continue;
                }
                if( std::vector<std::string> globs = packageJsonWorkspaceGlobs( pj ); !globs.empty() )
                {
                    decls.push_back( { dir, std::move( globs ) } );
                }
                manifests.emplace_back( dir, std::move( pj ) );
            }
        }
        for( auto& [ dir, pj ] : manifests )
        {
            addMember( decls, dir, std::move( pj ) );
        }
        discloseUnparsedManifests( unparsed, decls );
        configs_.setMemberDirs( &memberDirByName_ );
    }

    // lerna.json `packages` (lerna's default `packages/*` when absent) or rush.json `projects[].projectFolder`: the
    // same member rule as package.json workspaces. One that does not parse is disclosed.
    void addToolDecl( const std::string& rel, const std::string& dir, const std::string& bytes, std::vector<WorkspaceDecl>& decls )
    {
        JsonNode cfg;
        if( !parseJsonObject( bytes, cfg ) )
        {
            configs_.noteUnread( rel );
            return;
        }
        if( std::vector<std::string> globs = toolGlobs( fileNamed( rel, "lerna.json" ), cfg ); !globs.empty() )
        {
            decls.push_back( { dir, std::move( globs ) } );
        }
    }

    static std::vector<std::string> toolGlobs( bool lerna, const JsonNode& cfg )
    {
        if( lerna )
        {
            const JsonNode* ps = cfg.get( "packages" );
            return ps != nullptr ? globList( ps ) : std::vector<std::string>{ "packages/*" };
        }
        std::vector<std::string> out;
        const JsonNode*          projects = cfg.get( "projects" );
        for( const JsonNode& pr : projects != nullptr ? projects->vals : std::vector<JsonNode>{} )
        {
            if( const JsonNode* folder = pr.kind == JsonNode::Kind::Obj ? pr.get( "projectFolder" ) : nullptr; folder != nullptr && folder->kind == JsonNode::Kind::Str )
            {
                out.push_back( folder->str );
            }
        }
        return out;
    }

    // A package.json that does not parse was not read: disclosed when it could declare workspaces or be a member.
    void discloseUnparsedManifests( const std::vector<std::pair<std::string, bool>>& unparsed, const std::vector<WorkspaceDecl>& decls )
    {
        for( const auto& [ rel, mentionsWorkspaces ] : unparsed )
        {
            const std::string dir( includerDir( rel ) );
            if( mentionsWorkspaces || std::any_of( decls.begin(), decls.end(), [ & ]( const WorkspaceDecl& d ) { return d.admits( dir ); } ) )
            {
                configs_.noteUnread( rel );
            }
        }
    }

    // One package.json: a member when a declaration admits its directory and it names itself.
    void addMember( const std::vector<WorkspaceDecl>& decls, const std::string& dir, JsonNode&& pj )
    {
        Member m;
        m.dir      = dir;
        m.pnpmOnly = true;
        for( const WorkspaceDecl& d : decls )
        {
            if( d.admits( dir ) )
            {
                m.declDirs.push_back( d.dir );
                m.pnpmOnly = m.pnpmOnly && d.pnpm;
            }
        }
        const JsonNode* name = pj.get( "name" );
        if( m.declDirs.empty() || name == nullptr || name->kind != JsonNode::Kind::Str || name->str.empty() )
        {
            return;
        }
        m.manifest = manifests_.size();
        membersByName_[ name->str ].push_back( members_.size() );
        if( const auto [ it, fresh ] = memberDirByName_.emplace( name->str, dir ); !fresh && it->second != dir )
        {
            it->second = "\x1f";   // two members, one name: no single package to read as an `extends` base
        }
        manifests_.push_back( std::move( pj ) );
        members_.push_back( std::move( m ) );
        ENSURES( manifests_.size() == members_.size() );
    }
};

// Could a TS/JS import land on this file at all? Not on a file of another import dialect (C-family, Python, Rust,
// Go, shell, Ruby, Lua, Elixir): no module specifier resolves there. Everything else — TS/JS itself and the files
// with no import dialect here (json, a .vue component, …) — could be, so a count that concerns it is disclosed.
// --impact asks this of its def files, so a C++ symbol's import tier never pays for a TS alias elsewhere in the tree.
inline bool couldBeTsImportTarget( std::string_view path ) noexcept
{
    return dialectOrUnclaimed( path, IncludeLang::Ts );
}

// Is this include a counting candidate at all: a TS/JS importer's bare specifier (not `.`-relative, not absolute).
inline bool isBareTsSpecifier( std::string_view includerPath, std::string_view target ) noexcept
{
    return !target.empty() && target.front() != '.' && target.front() != '/' && includeLangOf( includerPath ) == IncludeLang::Ts;
}
} // namespace tsimport

// The root-relative directories holding an indexed pyproject.toml, and the uv workspaces those files declare. The member globs
// are a WorkspaceDecl, the declaration package.json workspaces use (a later `!glob` excludes).
struct PyprojectScan
{
    std::vector<std::string>             dirs;
    std::vector<tsimport::WorkspaceDecl> workspaces;
};

// Only an indexed pyproject.toml is read: the tree key pins its content, so an index built over this adjacency can be kept
// (verbfs_slotreg.h, `nowrite=reads`). A probe for one that is not there would be a read nothing pins.
inline PyprojectScan scanPyprojects( const IngestResult& ing )
{
    PyprojectScan out;
    for( std::uint32_t f = 0; f < std::uint32_t( ing.files.size() ); ++f )
    {
        const std::string_view rel = rootRelPath( ing, f );
        const std::size_t      cut = rel.rfind( '/' );
        if( rel.substr( cut == std::string_view::npos ? 0 : cut + 1 ) != "pyproject.toml" )
        {
            continue;
        }
        const std::string dir( rel.substr( 0, cut == std::string_view::npos ? 0 : cut ) );
        out.dirs.push_back( dir );
        const std::optional<std::string> text = docparse::detail::readWholeFile( diskPath( ing, f ) );
        if( std::vector<std::string> globs = text ? uvWorkspaceGlobs( *text ) : std::vector<std::string>{}; !globs.empty() )
        {
            out.workspaces.push_back( tsimport::WorkspaceDecl{ dir, std::move( globs ) } );
        }
    }
    return out;
}

// #998: the uv workspace's member roots (PythonWorkspace, above resolvePythonImport), built once per include-adjacency build.
inline PythonWorkspace buildPythonWorkspace( const IngestResult& ing )
{
    const PyprojectScan pyprojects = scanPyprojects( ing );
    PythonWorkspace     out;
    if( pyprojects.workspaces.empty() )
    {
        return out;
    }
    const HashSet<std::string> srcLayouts = layoutDirsOf( ing, IncludeLang::Python, "src", /*rootCounts=*/false );
    for( const std::string& dir : pyprojects.dirs )
    {
        for( const tsimport::WorkspaceDecl& d : pyprojects.workspaces )
        {
            if( d.admits( dir ) )
            {
                out.roots.push_back( { srcLayouts.contains( dir ) ? dir + "/src" : dir, d.dir } );
            }
        }
    }
    std::ranges::sort( out.roots );
    out.roots.erase( std::unique( out.roots.begin(), out.roots.end() ), out.roots.end() );
    return out;
}

// A file whose directives can carry a C #include chain: a C-family file, or one no include dialect claims (an `.inc`, a
// `.def`: whatever the crawl made of it, its directives are not another dialect's imports). Every other dialect's directive
// names a module of its own language, so a chain of #includes passes through such a file only if some #include names one.
inline bool cChainIncluder( std::string_view path ) noexcept
{
    return dialectOrUnclaimed( path, IncludeLang::CFamily );
}

// #220 part 2: the two disclosures the resolver adds beside imports_unresolved= (see buildPreciseIncludeAdjWithContext).
struct TsImportExtras
{
    std::uint64_t declarationOnly = 0;   // directives whose edge is to a .d.ts (imports_dts=)
    std::uint64_t extendsUnread   = 0;   // configs with an unread base that could have changed an answer (tsconfig_unread=)
};

// The project-config resolver of bare TS/JS specifiers (tsimport::ImportResolver), built on the first one that reaches it,
// so a tree without one reads no config file. `fileIndex` keys are lexicalNormalize( rootRelPath ), as buildPreciseIncludeAdj's.
struct BareTsResolver
{
    const IngestResult&                        ing;
    const HashMap<std::string, std::uint32_t>& fileIndex;
    std::optional<tsimport::ImportResolver>    resolver;
};

// #220 part 2: one bare TS/JS specifier `importerFileId` wrote, through the project's own config.
// Multi-root: an answer in another root is not evidence (joinNormalizeLookup's rule 1), so it stays unresolved.
// The ONE resolution of such a specifier: the file edge (resolveBareTsImport) and the named-import binder (#711, graph.h
// resolveJsImportModule: a tsconfig `paths` alias `@/x` pins the call as a relative import does) both read it.
inline tsimport::Outcome resolveBareTsSpecifier( BareTsResolver& bare, const WsIncludeCtx* ws, std::uint32_t importerFileId, std::string_view spec )
{
    if( !bare.resolver )
    {
        bare.resolver.emplace( bare.ing, bare.fileIndex );
    }
    tsimport::Outcome o = bare.resolver->resolve( lexicalNormalize( rootRelPath( bare.ing, importerFileId ) ), spec );
    if( o.file != kNoFile && ws != nullptr && ( *ws->fileRoot )[ o.file ] != ( *ws->fileRoot )[ importerFileId ] )
    {
        o = { kNoFile, tsimport::Verdict::InRepoUnresolved };
    }
    return o;
}

// The file edge of one bare TS/JS specifier the relative branch left unresolved: resolveBareTsSpecifier's target or
// kNoFile, with its verdict tallied.
inline std::uint32_t resolveBareTsImport( BareTsResolver& bare, const WsIncludeCtx* ws, const Include& inc, std::uint64_t* unresolvedOut,
                                          TsImportExtras* extrasOut )
{
    const tsimport::Outcome o = resolveBareTsSpecifier( bare, ws, inc.fileId, inc.target );
    if( o.verdict == tsimport::Verdict::InRepoUnresolved && unresolvedOut != nullptr )
    {
        ++*unresolvedOut;
    }
    if( o.verdict == tsimport::Verdict::Declaration && extrasOut != nullptr )
    {
        ++extrasOut->declarationOnly;
    }
    return o.file;
}

// `lazyPairsOut` (kParserVer 72, fnbody-require lane): optional, default nullptr — purely additive, every
// existing call site is unaffected. When non-null, keyed by (fromFileId<<32 | toFileId), value = "every
// Include occurrence resolving to this edge so far was lazy" (Include::isLazy) in bit kPairLazy, and (#995) "… was
// deferred" (Include::isDeferred) in bit kPairDeferred — see recordLazyPair above.
// Independent of `dedup`: keyed by file-id PAIR, not by adj's post-sort indices, so it stays correct
// whichever adjacency shape the caller asked for.
// `forCallNarrow` (parser version 93): true ⇒ Include records read off a VALUE position (Include::isValueUse — a
// constant argument, a rescue class) are left out. Those are dependencies of the file and every dependency view
// keeps them, but they are not import evidence for a bare call: `notify(Dev::Config)` beside `record.update!` says
// nothing about `record`, and buildGraph's narrow bound 1,017 discourse call sites on that reading, 19 of 20
// sampled wrong (PR #139 review). Only buildGraph's fileIncludes passes true; the default keeps every consumer
// byte-identical. It also keeps a C/C++ quote include at the includer's directory (no include-root probe) in the adjacency
// it returns. `rootNarrowOut` (CPP-EXTQUAL-VETO, read only with forCallNarrow): when non-null, the root probe runs too, and
// when it draws any edge, *rootNarrowOut receives the returned edges PLUS those — Rule 3's adjacency (kCallNarrowReadsCIncludeRoots).
// Left untouched when the probe drew nothing (a tree with no C/C++ root include), so the caller reuses the one closure.
// `importsUnresolvedOut` (#220 part 1): optional, default nullptr — when non-null it receives how many TS/JS bare
// import directives drew no edge although they name something in this tree (tsimport::ImportResolver's
// InRepoUnresolved verdict), plus the C/C++ quote includes two include roots both hold (resolveCIncludeRoots: no edge,
// never a guess by probe order). Counted in DIRECTIVES, lazy ones included, so the dedup=true and dedup=false builds
// agree on it.
// `cChainOnly` (lane PF1, test/headerstaticadjcheck.sh): true ⇒ only the directives of a cChainIncluder file are resolved —
// the adjacency a C #include chain is read from (valuerefindex.h headerStaticVisibleFrom), without resolving every Python
// import, TS specifier, Rust use tree and Ruby constant of the tree to get it. Each directive resolves on its own, so the
// edges it keeps are the whole-corpus build's edges for those includers; the caller owns the one case they do not suffice.
// #220 part 2: every caller now gets the EDGES — a bare TS/JS specifier the relative branch left unresolved is handed
// to tsimport::ImportResolver (built on the first such specifier, so a tree without one reads no config file), and
// what it resolves is an edge exactly like a relative import's. `extrasOut` (optional) receives its two disclosures:
// how many of those edges land only on a declaration file, and how many owning configs name an unread `extends` base.
//
// L3 INCLUDE-ADJ-MEMO (r1204): how many times this process resolved the include adjacency a verb reads (every build but
// buildGraph's call-narrow one, a different graph built once per cold graph build). RIPWIRE_STATS=1 prints one stderr line
// per build, `[stats] include_adj adjacency_builds=<running count> dedup= cchain= lazy=`, so the last line is the process
// total (test/includeadjmemocheck.sh). A count of work: no answer reads it.
inline std::atomic<std::uint32_t> gIncludeAdjBuilds{ 0 };
inline void noteIncludeAdjBuild( bool forCallNarrow, bool dedup, bool cChainOnly, bool lazy )
{
    if( forCallNarrow )
    {
        return;
    }
    const std::uint32_t nth = gIncludeAdjBuilds.fetch_add( 1, std::memory_order_relaxed ) + 1;
    if( memstats::enabled() )
    {
        rw::emitTo( stderr, "[stats] include_adj adjacency_builds={} dedup={} cchain={} lazy={}\n", nth, int( dedup ), int( cChainOnly ), int( lazy ) );
    }
}

inline std::pair<rw::FileAdjacency, WsIncludeCtx> buildPreciseIncludeAdjWithContext( const IngestResult& ing, bool dedup = true,
                                                                       HashMap<std::uint64_t, char>* lazyPairsOut = nullptr,
                                                                       bool forCallNarrow = false,
                                                                       std::uint64_t* importsUnresolvedOut = nullptr,
                                                                       TsImportExtras* extrasOut = nullptr,
                                                                       rw::FileAdjacency* rootNarrowOut = nullptr,
                                                                       bool cChainOnly = false )
{
    PROFILE_SCOPE_DESCRIBE( "buildGraph/2a: precise include adjacency (resolve.h)" );
    noteIncludeAdjBuild( forCallNarrow, dedup, cChainOnly, lazyPairsOut != nullptr );
    const std::uint32_t F = std::uint32_t( ing.files.size() );
    std::vector<std::uint32_t> edgeFrom, edgeTo;   // parallel, in directive order; FileAdjacency::fromEdges keeps that order per row
    edgeFrom.reserve( ing.includes.size() );
    edgeTo.reserve( ing.includes.size() );
    if( importsUnresolvedOut != nullptr )
    {
        *importsUnresolvedOut = 0;
    }
    if( extrasOut != nullptr )
    {
        *extrasOut = {};
    }
    if( ing.includes.empty() )
    {
        return { rw::FileAdjacency( F ), {} };
    }

    // path → fileId over the canonical (sorted) file list. The KEY is the LEXICALLY-NORMALIZED ROOT-RELATIVE
    // path (rootRelPath, model.h), NOT the raw ing.files spelling, and every includer path handed to a Step-A
    // below is the same view. Two defects this closes, both of the "answer moves with how the root was typed"
    // kind (#228): a Python absolute import probes an EMPTY base, which named the crawl root only when the root
    // was typed `.`, so "$PWD" (and every MCP session, and the --quality-delta HEAD side) lost the edge; and a
    // root typed `../repo` stores `../repo/x.h`, which lexicalNormalize refuses as an escape — every key came
    // out empty and every include in the tree went unresolved. Relative to the root, both spellings are the
    // `.` spelling, and a `..` that climbs above the root is unresolved under all of them. Normalizing BOTH
    // sides through the same lexical rule still makes `./render/shader.h` and a resolved `render/shader.h`
    // agree. Pure + deterministic (no I/O). Multi-root keeps its labeled keys: rootRelPath is the identity there.
    HashMap<std::string, std::uint32_t> fileIndex;
    fileIndex.reserve( F );
    const bool       cIncludeRoots = !forCallNarrow || rootNarrowOut != nullptr;   // C-ROOT-INCLUDE: the seam (see kCallNarrowReadsCIncludeRoots)
    std::vector<std::uint32_t> rootFrom, rootTo;   // forCallNarrow: the edges only the root probe drew, kept out of the returned adjacency
    std::optional<GoModuleCensus> goCensus;        // #999: read by the first Go import that a replace takes to a sibling root
    CIncludeBaseDirs cBaseDirs;                                                          // F2: the include-root directories the tree holds
    for( std::uint32_t f = 0; f < F; ++f )
    {
        const auto placed = fileIndex.emplace( lexicalNormalize( rootRelPath( ing, f ) ), f );
        if( cIncludeRoots )
        {
            addCIncludeBaseDirsOf( placed.first->first, cBaseDirs );
        }
    }

    // ── Multi-root workspace context (§3.1): built ONLY for a merged workspace ingest — nullptr on every
    // single-root run, so the resolution below is byte-identical to today. Per-root pieces:
    //   * absIndex: lexicalNormalize(<root-realpath>/<rel>) → fileId (the disk-shape escape probe);
    //   * per-root Rust crate roots (a `use crate::…` must anchor in ITS OWN root, never another's).
    const bool  isWorkspace = !ing.fileRoot.empty() && !ing.rootLabels.empty();
    WsIncludeCtx wsCtx;
    const WsIncludeCtx* ws = nullptr;
    if( isWorkspace )
    {
        wsCtx.fileRoot   = &ing.fileRoot;
        wsCtx.rootAbs    = ing.rootReals;
        wsCtx.rootLabels = ing.rootLabels;
        wsCtx.absIndex.reserve( F );
        for( std::uint32_t f = 0; f < F; ++f )
        {
            const std::uint32_t     r     = ing.fileRoot[ f ];
            const std::string_view  rel   = stripRootLabel( ing.files[ f ], ing.rootLabels[ r ] );
            std::string abs = ing.rootReals[ r ];
            if( !rel.empty() ) { abs.push_back( '/' );  abs.append( rel ); }
            wsCtx.absIndex.emplace( lexicalNormalize( abs ), f );
        }

        // §3.2 cross-root config evidence: mine each root's go.mod `replace` + tsconfig.json `paths` (in
        // CANONICAL root order → deterministic alias order). Reads are workspace-only, off every hot path,
        // and parse to a pure function of the config bytes (warm==cold reads the same bytes ⇒ same aliases).
        for( std::uint32_t r = 0; r < ing.rootReals.size(); ++r )
        {
            if( const std::string gomod = readConfigBytes( ing.rootReals[ r ] + "/go.mod" ); !gomod.empty() )
            {
                parseGoModReplaces( gomod, r, ing.rootReals[ r ], wsCtx.configAliases );
            }
            if( const std::string tscfg = readConfigBytes( ing.rootReals[ r ] + "/tsconfig.json" ); !tscfg.empty() )
            {
                parseTsconfigPaths( tscfg, r, ing.rootReals[ r ], wsCtx.configAliases );
            }
        }
        ws = &wsCtx;
    }

    // Rust crate roots, PER FILE (RUST-ROOTS-A F1): `crate::` anchors at the crate the includer is compiled in (its nearest
    // Cargo.toml's target), never the first lib.rs of the tree; multi-root needs nothing extra, since a root's labeled paths
    // never reach another root's manifest. Empty when the tree holds no `.rs` file.
    const RustCrateRoots& rustRoots = rustCrateRootsOf( ing, fileIndex );   // built once per run, shared with the other passes
    std::vector<std::uint32_t>    rustTo;      // one directive's resolved files (a brace group may name several), reused
    std::vector<std::string_view> rustInline;  // the inline modules around one directive, reused

    const PythonWorkspace                     pyWorkspace   = buildPythonWorkspace( ing );   // #998: empty unless a pyproject.toml declares [tool.uv.workspace]
    const DartPackages                        dartPackages  = buildDartPackages( ing );   // #551: `package:` URIs; empty unless a .dart file exists
    const HashMap<std::string, std::uint32_t> elixirModules = buildElixirModuleIndex( ing );
    const HashMap<std::string, std::uint32_t>* moduleIndex = elixirModules.empty() ? nullptr : &elixirModules;
    const RubyConstantIndex                   rubyConsts    = buildRubyConstantIndex( ing );   // parser version 82; empty unless a symbolic directive exists
    HashMap<std::string, std::pair<std::uint32_t, std::uint32_t>> rubyMemo;

    BareTsResolver tsResolver{ ing, fileIndex, std::nullopt };   // #220: built on the first bare TS/JS specifier that missed
    // #478 gap 1: a from-import member's submodule is a DEPENDENCY of the file and every dependency view keeps it, but it is not
    // import evidence for a bare call — `from pkg import mod` makes no name of mod visible unqualified — so, like an
    // Include::isValueUse record, buildGraph's call narrow (forCallNarrow) leaves it out and the call graph is unchanged.
    const std::vector<PythonMemberSite> memberSites = forCallNarrow || cChainOnly ? std::vector<PythonMemberSite>{} : pythonFromImportMembers( ing );
    std::vector<std::uint32_t>          memberFiles;
    TsImportMemo tsMemo( F );                              // PATH-NORM: this build's (dir, specifier) → answer
    for( const Include& inc : ing.includes )
    {
        if( inc.fileId >= F || ( cChainOnly && !cChainIncluder( rootRelPath( ing, inc.fileId ) ) ) )
        {
            continue;
        }
        if( inc.isSymbolic )
        {
            if( forCallNarrow && inc.isValueUse )
            {
                continue;   // a dependency, not import evidence — see the parameter note above
            }
            // A Ruby constant: index + lexical rule, and an edge to EVERY definer (multiplicity — see the
            // RubyConstantIndex note), none from a definer itself (rubyDefinersToEdge). Self-includes are dropped
            // exactly as on the path branch below.
            const auto [ off, cnt ] = rubyDefinersToEdge( rubyConsts, rubyMemo, inc, forCallNarrow );
            for( std::uint32_t k = 0; k < cnt; ++k )
            {
                const std::uint32_t to = rubyConsts.files[ off + k ];
                if( to == inc.fileId )
                {
                    continue;
                }
                edgeFrom.push_back( inc.fileId );
                edgeTo.push_back( to );
                if( lazyPairsOut != nullptr )
                {
                    recordLazyPair( *lazyPairsOut, inc.fileId, to, inc );
                }
            }
            continue;
        }
        if( !rustRoots.empty() && includeLangOf( rootRelPath( ing, inc.fileId ) ) == IncludeLang::Rust )
        {
            const std::uint32_t rd = rustRoots.dirOf[ inc.fileId ];
            rustTo.clear();
            rustInline.clear();
            rustRoots.inlineChainAt( inc.fileId, inc.byte, rustInline );
            const RustSite site{ rd == kNoFile ? std::string_view() : std::string_view( rustRoots.dirs[ rd ] ), rd != kNoFile,
                                 rustRoots.isRoot[ inc.fileId ] != 0, rustInline };
            resolveRustUseTree( rootRelPath( ing, inc.fileId ), inc.target, fileIndex, site, ws, inc.fileId, rustTo, !forCallNarrow || kCallNarrowReadsRustUseTrees );
            for( const std::uint32_t to : rustTo )
            {
                if( to == inc.fileId )
                {
                    continue; // self-include → contributes nothing
                }
                edgeFrom.push_back( inc.fileId );
                edgeTo.push_back( to );
                if( lazyPairsOut != nullptr )
                {
                    recordLazyPair( *lazyPairsOut, inc.fileId, to, inc );
                }
            }
            continue;
        }
        const std::string_view includerPath = rootRelPath( ing, inc.fileId );
        const IncludeLang includerLang = includeLangOf( includerPath );
        if( forCallNarrow && includerLang == IncludeLang::Dart )
        {
            continue;   // #551 draws Dart's file edges only: a Dart import is no call-narrow evidence yet (`import 'x.dart' as p;` makes
                        // no bare name of x visible, and show/hide lists are unread), so the call graph keeps its declined Dart calls
        }
        std::uint32_t to = ( !inc.target.empty() && includerLang == IncludeLang::Ts )
                         ? tsMemo.resolve( includerPath, inc.target, fileIndex, ws, inc.fileId )   // resolvePreciseInclude's Ts case, memoized
                         : includerLang == IncludeLang::Dart
                         ? resolveDartImport( includerPath, inc.target, fileIndex, &dartPackages, ws, inc.fileId )   // its Dart case, with the census
                         : resolvePreciseInclude( includerPath, inc.target, inc.isAngle, fileIndex, {}, false, ws, inc.fileId, moduleIndex,
                                                  pyWorkspace.empty() ? nullptr : &pyWorkspace );
        if( to == kNoFile && cIncludeRoots )
        {
            to = resolveCQuoteAtRoots( inc, includerPath, fileIndex, cBaseDirs, ws, importsUnresolvedOut );
            if( forCallNarrow && to != kNoFile && to != inc.fileId )
            {
                rootFrom.push_back( inc.fileId );   // Rule 3's edge only (rootNarrowOut); every other call-narrow reader keeps the includer directory
                rootTo.push_back( to );
                continue;
            }
        }
        if( to != kNoFile && includerLang == IncludeLang::Go && !forCallNarrow )
        {
            to = goReplaceTarget( ing, goCensus, inc, to );
        }
        if( to == kNoFile && tsimport::isBareTsSpecifier( includerPath, inc.target ) )
        {
            to = resolveBareTsImport( tsResolver, ws, inc, importsUnresolvedOut, extrasOut );
        }
        if( to != kNoFile && to != inc.fileId )   // unresolved or self-include → contributes nothing
        {
            edgeFrom.push_back( inc.fileId );
            edgeTo.push_back( to );
            if( lazyPairsOut != nullptr )
            {
                recordLazyPair( *lazyPairsOut, inc.fileId, to, inc );
            }
        }
        if( memberSites.empty() || includeLangOf( rootRelPath( ing, inc.fileId ) ) != IncludeLang::Python )
        {
            continue;   // no from-import members in this build, or not a Python includer: nothing to look up
        }
        // #478 gap 1: the submodules a from-import's members name, confined to the package `to` resolved to (kNoFile — a
        // namespace package has no __init__.py — keeps the full probe; a self-resolve, `from . import x` in an __init__.py, confines too). Left out of the call narrow (memberSites is empty there): see its note above.
        pythonMemberFiles( ing, memberSites, inc, to, fileIndex, ws, pyWorkspace.empty() ? nullptr : &pyWorkspace, memberFiles );
        for( const std::uint32_t m : memberFiles )
        {
            edgeFrom.push_back( inc.fileId );
            edgeTo.push_back( m );
            if( lazyPairsOut != nullptr )
            {
                recordLazyPair( *lazyPairsOut, inc.fileId, m, inc );
            }
        }
    }
    // GO-IDENTITY G0: every dependency view reads a Go file's package imports; the call narrow does not (a bare Go call names
    // its own package, never an imported one, and a qualified one is proven by its import path: FalseEdgeRules)
    if( !forCallNarrow && !cChainOnly )
    {
        const std::size_t goFrom = edgeFrom.size();
        appendGoPackageEdges( ing, edgeFrom, edgeTo );
        for( std::size_t k = goFrom; lazyPairsOut != nullptr && k < edgeFrom.size(); ++k )
        {
            recordLazyPair( *lazyPairsOut, edgeFrom[ k ], edgeTo[ k ], Include{} );   // a load-time dependency: neither lazy nor deferred
        }
    }
    if( extrasOut != nullptr )
    {
        *extrasOut = TsImportExtras{ extrasOut->declarationOnly, tsResolver.resolver ? tsResolver.resolver->extendsUnread() : 0 };
    }
    if( rootNarrowOut != nullptr && !rootFrom.empty() )
    {
        std::vector<std::uint32_t> allFrom( edgeFrom ), allTo( edgeTo );
        allFrom.insert( allFrom.end(), rootFrom.begin(), rootFrom.end() );
        allTo.insert( allTo.end(), rootTo.begin(), rootTo.end() );
        *rootNarrowOut = rw::FileAdjacency::fromEdges( F, allFrom, allTo, dedup );
    }
    return { rw::FileAdjacency::fromEdges( F, edgeFrom, edgeTo, dedup ), std::move( wsCtx ) };
}

// ── L3 INCLUDE-ADJ-MEMO (r1204): one resolve of the include adjacency per IngestResult ─────────────────────────────────
// WHY. Six builders asked buildPreciseIncludeAdjWithContext for the same graph independently (--expand's sibling lift,
// DeclHome, importersOfFiles, resolveStructuralIncludeAdj, StaticIncludeCoupling, ValueRefIndex's C-chain build), so one
// warm --for on envoy resolved every directive of the corpus three times and --impact twice (perf/VERB_PERF_AUDIT_1204.md
// item 3: 7-26 % of the main thread).
//
// WHAT ONE BUILD SERVES. The memo keeps ONE build: un-deduped, lazy pairs recorded, both counts. Each caller's flags are
// applied to it, never recomputed:
//   * `dedup` is read only by the closing FileAdjacency::fromEdges; the edges, the lazy pairs and both counts do not read it.
//     The memo re-runs fromEdges with the caller's flag over the build's own edges in the build's own order (a row of the
//     un-deduped form IS its edges in directive order), so the same function sees the same input.
//   * `lazyPairsOut` only adds a side output. It is merged into the caller's map with recordLazyPair's own AND rule.
//   * `cChainOnly` keeps the directives of cChainIncluder files. Each directive resolves on its own (fileIndex, cBaseDirs,
//     the Ruby/TS memos and the Rust roots are pure functions of the ingest, and memberSites belong to Python includers),
//     so the narrowed build's edges are exactly the whole build's edges whose source is such an includer: the memo filters.
//     A C-chain request that finds no build in the memo builds the whole graph when those includers hold at least half the
//     directives (the narrowed build saves at most the other half, and the whole one serves every later caller), else the
//     narrowed graph alone, kept in its own slot (cpython, vscode: a few C files in a large tree).
// buildGraph's call-narrow build (forCallNarrow) is a different graph and is not memoized.
//
// WHEN IT IS SERVED. Only to the IngestResult it was built from, identified by the data pointer and size of the two arrays
// a build reads rows from (files, includes). A copy shares the slot pointer (model.h) but has other arrays: it takes a slot of
// its own (includeAdjMemoOf) and builds there, leaving its source's slot as it was. Never while the dependency log is armed (infra/depwatch.h): an armed computation records the
// config reads its result depends on (tsconfig files), and a served adjacency reads nothing — the build runs as before and
// the memo is left as it was. Not stored in the warm snapshot: the whole build reads config files the tree key does not pin
// (the slotreg rule, verbfs_slotreg.h `nowrite=reads`).
struct IncludeAdjMemo
{
    std::mutex                   guard;
    const void*                  filesRows    = nullptr;
    std::size_t                  filesSize    = 0;
    const void*                  includesRows = nullptr;
    std::size_t                  includesSize = 0;
    std::optional<rw::FileAdjacency> whole;            // un-deduped, directive order within a row
    HashMap<std::uint64_t, char> lazyPairs;            // of `whole`
    std::uint64_t                importsUnresolved = 0;
    TsImportExtras               extras;
    std::optional<rw::FileAdjacency> cChain;           // the narrowed build (deduped), when it was built alone
};

// A copied IngestResult shares its source's slot pointer. When that slot is already claimed for OTHER arrays, this ingest takes a slot of
// its own instead of resetting the shared one (CodeRabbit #1009 #20: two copies asked in turn reset each other's adjacency, and every
// request rebuilt it). The ingest that claimed the slot keeps it; a re-filled ingest (new arrays) gets a fresh slot, as the reset gave.
inline bool includeAdjMemoClaimedElsewhere( IncludeAdjMemo& m, const IngestResult& ing )
{
    const std::scoped_lock hold( m.guard );
    return m.filesRows != nullptr
        && ( m.filesRows != ing.files.data() || m.filesSize != ing.files.size() || m.includesRows != ing.includes.data() || m.includesSize != ing.includes.size() );
}

inline std::shared_ptr<IncludeAdjMemo> includeAdjMemoOf( const IngestResult& ing )
{
    static std::mutex      slotGuard;   // the slot is a mutable member: two threads asking about one ingest must not both fill it
    const std::scoped_lock hold( slotGuard );
    if( !ing.includeAdjMemo || includeAdjMemoClaimedElsewhere( *ing.includeAdjMemo, ing ) )
    {
        ing.includeAdjMemo = std::make_shared<IncludeAdjMemo>();
    }
    return ing.includeAdjMemo;
}

// Caller holds m.guard. A slot built for other arrays (a copy, a re-filled ingest) is emptied first.
inline void claimIncludeAdjMemo( IncludeAdjMemo& m, const IngestResult& ing )
{
    if( m.filesRows == ing.files.data() && m.filesSize == ing.files.size() && m.includesRows == ing.includes.data() && m.includesSize == ing.includes.size() )
    {
        return;
    }
    m.filesRows    = ing.files.data();
    m.filesSize    = ing.files.size();
    m.includesRows = ing.includes.data();
    m.includesSize = ing.includes.size();
    m.whole.reset();
    m.lazyPairs.clear();
    m.importsUnresolved = 0;
    m.extras            = {};
    m.cChain.reset();
}

// Caller holds m.guard.
inline const rw::FileAdjacency& wholeIncludeAdjOf( IncludeAdjMemo& m, const IngestResult& ing )
{
    if( !m.whole )
    {
        HashMap<std::uint64_t, char> lazyPairs;   // the builder's lazy-pair table (a value is read: 0 once an eager import of the pair is seen)
        std::uint64_t                unresolved = 0;
        TsImportExtras               extras;
        rw::FileAdjacency rows = buildPreciseIncludeAdjWithContext( ing, /*dedup=*/false, &lazyPairs, /*forCallNarrow=*/false, &unresolved, &extras ).first;
        m.lazyPairs         = std::move( lazyPairs );
        m.importsUnresolved = unresolved;
        m.extras            = extras;
        m.whole.emplace( std::move( rows ) );
    }
    return *m.whole;
}

// The caller's shape of the kept rows: fromEdges over the rows' edges, in order, keeping the sources `keep` accepts.
template <class Keep>
inline rw::FileAdjacency reshapeIncludeAdj( const rw::FileAdjacency& rows, bool dedup, Keep&& keep )
{
    std::vector<std::uint32_t> from, to;
    from.reserve( rows.edgeCount() );
    to.reserve( rows.edgeCount() );
    for( std::uint32_t f = 0; f < rows.size(); ++f )
    {
        if( !keep( f ) )
        {
            continue;
        }
        for( const std::uint32_t t : rows[f] )
        {
            from.push_back( f );
            to.push_back( t );
        }
    }
    return rw::FileAdjacency::fromEdges( std::uint32_t( rows.size() ), from, to, dedup );
}

inline rw::FileAdjacency buildPreciseIncludeAdj( const IngestResult& ing, bool dedup = true,
                                         HashMap<std::uint64_t, char>* lazyPairsOut = nullptr,
                                         std::uint64_t* importsUnresolvedOut = nullptr,
                                         TsImportExtras* extrasOut = nullptr )
{
    if( ing.includes.empty() || depwatch::armed() )
    {
        auto built = buildPreciseIncludeAdjWithContext( ing, dedup, lazyPairsOut, /*forCallNarrow=*/false, importsUnresolvedOut, extrasOut );
        return std::move( built.first );   // the adjacency alone; the workspace context stays with the one caller that needs it
    }
    const std::shared_ptr<IncludeAdjMemo> memo = includeAdjMemoOf( ing );
    const std::scoped_lock                hold( memo->guard );
    claimIncludeAdjMemo( *memo, ing );
    const rw::FileAdjacency& rows = wholeIncludeAdjOf( *memo, ing );
    if( lazyPairsOut != nullptr )
    {
        for( const auto& [ pair, bits ] : memo->lazyPairs )
        {
            if( const auto [ it, fresh ] = lazyPairsOut->try_emplace( pair, bits ); !fresh )
            {
                it->second = char( it->second & bits );   // recordLazyPair's rule: every occurrence of the pair
            }
        }
    }
    if( importsUnresolvedOut != nullptr )
    {
        *importsUnresolvedOut = memo->importsUnresolved;
    }
    if( extrasOut != nullptr )
    {
        *extrasOut = memo->extras;
    }
    return reshapeIncludeAdj( rows, dedup, []( std::uint32_t ) { return true; } );
}

// The C #include chain adjacency (buildPreciseIncludeAdjWithContext with cChainOnly, deduped), through the memo above.
inline rw::FileAdjacency buildCChainIncludeAdj( const IngestResult& ing )
{
    const auto narrowed = [ & ] { return buildPreciseIncludeAdjWithContext( ing, /*dedup=*/true, nullptr, false, nullptr, nullptr, nullptr, /*cChainOnly=*/true ).first; };
    if( ing.includes.empty() || depwatch::armed() )
    {
        return narrowed();
    }
    const std::uint32_t F = std::uint32_t( ing.files.size() );
    std::vector<char>   isChain( F, 0 );
    for( std::uint32_t f = 0; f < F; ++f )
    {
        isChain[f] = cChainIncluder( rootRelPath( ing, f ) ) ? 1 : 0;
    }
    const std::shared_ptr<IncludeAdjMemo> memo = includeAdjMemoOf( ing );
    const std::scoped_lock                hold( memo->guard );
    claimIncludeAdjMemo( *memo, ing );
    if( !memo->whole && memo->cChain )
    {
        return *memo->cChain;
    }
    if( !memo->whole )
    {
        const auto chainDirectives = std::ranges::count_if( ing.includes, [ & ]( const Include& inc ) { return inc.fileId < F && isChain[ inc.fileId ] != 0; } );
        if( std::size_t( chainDirectives ) * 2 < ing.includes.size() )
        {
            memo->cChain.emplace( narrowed() );
            return *memo->cChain;
        }
    }
    return reshapeIncludeAdj( wholeIncludeAdjOf( *memo, ing ), /*dedup=*/true, [ & ]( std::uint32_t f ) { return isChain[f] != 0; } );
}

// Transitive include-set per file: for each file f, the set of fileIds reachable from f by >= 1 include hop, f itself
// EXCLUDED, read in ascending id order. Cycle-safe (mutually-including headers each reach the other). A pure function of
// the adjacency. See infra/fileSetStore.h for the store and the fold, test/fileset_unit.cpp and
// test/includeprecisecheck.sh for the independent oracles.
// The fold runs under the memory guard (memguard::guardedFileClosure): it stops, disclosed, at the hard line, and
// RIPWIRE_TEST_FILESET_CHUNK_BITS (test only) forces its chunk size there.
inline rw::FileSetStore transitiveIncludeSet( const rw::FileAdjacency& adj )
{
    PROFILE_SCOPE_DESCRIBE( "buildGraph/2b: transitive include closure (resolve.h)" );
    return rw::memguard::guardedFileClosure( adj );
}

// ── S6-C canonical SCIP-style symbol strings ───────────────────────────────────────────────────────
// A stable, cross-language identity for a definition: `path::scope::name` (e.g. `src/math/quat.cpp::quatf::
// normalize`, or for TS/Py the module path is the prefix: `src/utils/foo.ts::Bar::baz`). The enclosing
// `scope` (class/namespace) is already captured at ingest (Symbol::scope — C++ + Python methods); the file
// path is the module prefix. Two same-named methods on different classes — the #1 `amb` source — get DISTINCT
// canonical ids (`…::A::compute` vs `…::B::compute`), so `--callers`/`--callees` stop confusing them and the
// resolver can break a k-way tie by locality (longest shared canonical prefix with the caller — same dir/scope
// wins). Degrades to the bare name when no scope is known (free functions, langs without scope capture) — that
// is exactly the case where a canonical id would ADD NOTHING (`id == name`), so the caller skips emitting it.
//
// Deterministic + allocation-disciplined: a pure string function of (path, scope, name); no map, no state.
inline std::string canonicalId( std::string_view path, std::string_view scope, std::string_view name )
{
    if( scope.empty() )
    {
        return std::string( name ); // free function / no enclosing scope → bare name (id == name; not emitted)
    }
    std::string id;
    id.reserve( path.size() + scope.size() + name.size() + 4 );
    id.append( path ).append( "::" ).append( scope ).append( "::" ).append( name );
    return id;
}

// The S6-C tie-break's SCORING key (Graph::localityKey) — canonicalId's spelling for a scoped symbol, and
// `path::name` (never the bare name) for an unscoped one. canonicalId's bare-name degrade is right for an
// IDENTITY (id == name, nothing to emit) and wrong for a LOCALITY score: it gave a module-level function zero
// shared segments with every caller, so it could never survive the tie-break against a same-file class method
// (docs/EVALS.md "Phase 3b"/"Phase 4": 10 of 23 disconfirmed pins on astropy). Read by the S6-C block only;
// id=, note keys, baseline keys and selectors keep canonicalId.
inline std::string localityKeyOf( std::string_view path, std::string_view scope, std::string_view name )
{
    return scope.empty() ? std::string( path ).append( "::" ).append( name ) : canonicalId( path, scope, name );
}

// §B1.3: canonicalId over a symbol whose PATH SEGMENT is made relative to `root` — the one identity rule two
// unrelated subsystems both need. quality.h's baselineCanonId (a committed baseline must key the same way
// whether it was taken by `ripwire .` or `ripwire /abs/repo`) and serialize.h's field-note target (a note is
// stored under a root-relative id) each spelled it out separately; two subsystems that must AGREE on one
// identity while deriving it independently is how they drift. Pure string function of (path, root, scope,
// name), so both keep their determinism contract. Degrades exactly as canonicalId does: no scope ⇒ the bare
// name, and the root-relative path segment is then unused.
inline std::string canonicalIdRelTo( const IngestResult& ing, const Symbol& s, std::string_view root )
{
    return canonicalId( relForHash( ing.files[ s.fileId ], root ), s.scope, s.name );
}

// R-R (root-relative emission): the EMITTED canonical id — the `id=` attribute, its JSON twin, and the MCP
// content handle all key on this. Same rule as canonicalIdRelTo above, plus the empty-root degrade every
// emitter's `pathRel` lambda already applies to `p=`, so the two attributes of one row can never disagree
// about how a file is spelled.
//
// WHY THE DEGRADE IS NOT OPTIONAL. `root` is empty on exactly one path — a MULTI-ROOT run, where ing.files
// already hold the labeled `<label>/<root-relative-path>` identity and there is no single root to strip.
// Handing relForHash an empty root there would be actively wrong for an ABSOLUTE spelling: its residual
// leading-'/' normalization turns "/abs/x.h" into "abs/x.h", a path that resolves to nothing. So empty root
// ⇒ emit the stored spelling verbatim, which is already relative in the only case that reaches it.
//
// This is the emission side ONLY. It must never displace g.canonId (resolution, overload-set identity),
// quality's Regression::key, or any pathQualifiedKey — those are storage, and storage does not move here.
// It costs nothing on a relative-root run (relForHash strips a leading "./" the emitter would strip anyway)
// and, on an absolute-root run, removes the checkout prefix that every ranked row was paying per-row for a
// fact the envelope states once.
inline std::string canonicalIdForEmit( const IngestResult& ing, const Symbol& s, std::string_view root )
{
    return root.empty() ? canonicalId( ing.files[ s.fileId ], s.scope, s.name )
                        : canonicalIdRelTo( ing, s, root );
}

// The most shared-locality credit (sharedLocality below) the S6-C tie-break may give a candidate for this call: the whole
// canonical id, except for a NamedVar receiver whose type no receiver rule (2, 2c, 2b) established — an untyped local, a
// member Rule 2b cannot read, a typed variable whose type defines no such method. That receiver stops at the end of the
// caller's FILE segment, `path::` (`callerPath` is the path localityKeyOf built the caller's key from), so same-file and
// same-directory locality still count and the CLASS segment does not (2026-09-16, test/localitycheck.sh arms 5-9). The
// receiver names SOME object and nothing says it is one of the caller's class, so the caller's own class winning the
// scope credit is anti-evidence — the tie-break used to grant it on the premise "a typed var already narrowed above",
// and a receiver no rule typed never narrowed. Measured in isolation with --pin-census (before vs after): rocksdb 121
// call sites leave a locality decision for a split, a private C++ corpus 71, django 72, rails 145; this repo's src/,
// vue-core and go/net 0. Read samples: 14 of 14 rocksdb pins and 14 of 16 private ones were wrong, mostly delegation
// (`rep_->Name()` inside `Wrapper::Name`). Dropping the tie-break outright for these receivers moved no target on any of
// those seven corpora; it only relabelled the tiers whose one competitor is the caller itself (scored zero there) from
// `locality` to `unique`, losing their lpin= disclosure — so the file credit stays.
// STATED FLOOR, not closed here: the ladder's tier 1 still admits same-file candidates alone, so a delegation whose true
// target lives in another file lands on a same-file namesake before the tie-break runs.
inline std::size_t receiverLocalityCap( const Reference& r, bool receiverTypeNarrowed, std::string_view callerPath ) noexcept
{
    return ( r.recv == RecvKind::NamedVar && !receiverTypeNarrowed ) ? callerPath.size() + 2 : std::numeric_limits<std::size_t>::max();
}

// Shared-locality score of two canonical ids — counted in characters, but ONLY over WHOLE matching SEGMENTS.
// A canonical id is `path/to/file.ext::scope::name`, so its real structural boundaries are the `/` (directory)
// and `::` (scope/name) delimiters. The resolution tie-break wants "nearer" = same file > same class/scope >
// same directory; that is a comparison on those discrete SEGMENTS, NOT on raw bytes.
//
// A RAW byte prefix is wrong (adversarial HIGH-1): two unrelated classes that merely start with the same letter
// (`Xenon` caller vs class `Xtra`) share a longer leading byte-run *inside* one scope segment than the genuinely
// correct class (`Bravo`) — so a byte-prefix tie-break confidently picks the wrong target and reports it as
// unambiguous. A partial overlap WITHIN a segment is not locality, so it must count as ZERO.
//
// This returns the length of the longest common prefix that ENDS EXACTLY ON A SHARED SEGMENT BOUNDARY — i.e. the
// last `/`/`::` that both ids reached identically (or the whole string when both end together with the final
// segment fully matched). Bytes in a partially-matching segment past that boundary contribute nothing. So
// `Xenon`-caller vs `Xtra`/`Bravo` both score only their shared PATH (equal) → no winner → the call stays
// honestly ambiguous, instead of a spurious `Xenon`↔`Xtra` win. Deterministic; pure function of the two views.
inline std::size_t sharedLocality( std::string_view a, std::string_view b ) noexcept
{
    const std::size_t n   = a.size() < b.size() ? a.size() : b.size();
    std::size_t       cut = 0;   // last byte position where a confirmed shared SEGMENT boundary ended
    std::size_t       i   = 0;
    while( i < n && a[i] == b[i] )
    {
        if( a[i] == '/' )                                        // directory delimiter (1 char) → boundary after it
        {
            ++i;
            cut = i;
        }
        else if( a[i] == ':' && i + 1 < n && a[i + 1] == ':' && b[i + 1] == ':' )   // scope delimiter `::` → boundary after it
        {
            i  += 2;
            cut = i;
        }
        else
        {
            ++i;
        }
    }
    // both ids consumed entirely with every byte equal → the final segment matched too → the whole string counts.
    if( i == a.size() && i == b.size() )
    {
        cut = i;
    }
    return cut;
}

// Rule 2's qualifier guard (test/narrowcheck.sh arms 17-24): whether a declaration's written QUALIFIED type text
// (Binding::importedName, "" when unqualified) names namespace `std`. A recorded type is its final segment and class
// names carry no namespace, so `std::map<K, V> m; m.find( k )` narrowed to any in-repo class named `map`. `std` is
// reserved to the implementation ([namespace.std]: a program adds nothing to it but specializations), so no in-repo
// class IS the `std::` type — refusing costs nothing but the rare standard-library source tree's own narrows.
// EVERY OTHER QUALIFIER STILL NARROWS, measured: refusing them all refused 424 in-repo narrows on rocksdb
// (`ROCKSDB_NAMESPACE::Status s; s.ok()`), 11 on a private C++ corpus and 9 on src/, every sampled one correct,
// and fixed no wrong edge outside `std`. STATED FLOOR: a qualifier that is neither `std` nor the class's own
// namespace (an external or alias-template type whose final segment an in-repo class shares) still narrows on the
// name — closing it needs the namespace chain in Symbol::scope (arm 24 pins it). The text is ingest_binds.h
// qualifiedNameText's, which already dropped a leading global `::` (`::std::map` arrives as `std::map`).
// Readers: the lexical lookup (Narrower::recvVarTypeName) answers "" for such a declaration; buildGraph's flat varType
// table TOMBSTONES the variable rather than skipping the record, because it cannot tell which of a function's
// declarations of the name is in scope at a call site (six `std::map` locals narrowed wrong on a private C++ corpus).
inline bool namesStdType( std::string_view qualified ) noexcept
{
    return qualified.starts_with( "std::" );
}

// The same fact for a member FIELD (test/fieldnarrowcheck.sh arm q): a compose reference for `std::string name_;` carries the
// type's final segment as its name and the namespace the type was written in as its qualifier (ingest_relations.h
// writtenTypeNamespace). The capture reads only the two-segment spelling, so that qualifier is one written namespace — never
// a nested one, and never an inline ABI namespace, which no conforming program spells. graph.h's two readers of the capture
// refuse it: buildFieldNarrowTables records no type for it (a tombstone when a same-named class's same-named field has a real
// type — a skip would hand that type to this field's calls), and the HAS-A edges draw none.
inline bool fieldTypeWrittenInStd( const Reference& r ) noexcept
{
    return r.isCompose && r.qualifier == "std";
}

// A C/C++/ObjC TYPE ALIAS record (ingest_relations.h captureTypeAlias): `typedef llvm::IRBuilder<F, I> CGBuilderBaseTy;` rides the
// compose shape as recvVar CGBuilderBaseTy, calleeName IRBuilder, qualifier llvm — with an EMPTY fieldName, so buildFieldNarrowTables
// never reads it as a member, and composeRel "alias", which the HAS-A edges refuse. addTypeAliasBases is its one reader.
inline bool isTypeAliasRecord( const Reference& r ) noexcept
{
    return r.isCompose && r.fieldName().empty() && r.composeRel() == "alias";
}

// The inheritance NAME graph's alias edges (graph.h chaUp): an alias NAME gains its target as a direct base, so a base walk that
// reaches the alias continues at the class it names — `class CGBuilderTy : public CGBuilderBaseTy` walks on to IRBuilder and
// IRBuilderBase (test/fieldnarrowcheck.sh arm t). chaUp ONLY: an alias is not a subclass, so no cone, --lego implementor or
// role="extends" use-site gains a member. Refused, as a written type is elsewhere: a target written in `std` (it names no in-repo
// class). NOT followed: an alias NAME that is also a real class somewhere in the corpus — a class-like symbol of that name at a
// line no alias record holds (a typedef is itself a Struct symbol at its name's line). The graph keys classes by bare name, so
// `using Base = Foo;` in one class would otherwise hand Foo's methods to every class that derives from an unrelated `Base`.
// Same-named aliases with different targets keep BOTH as bases: the walk's one-hit-per-level rule refuses a real tie.
inline void addTypeAliasBases( const IngestResult& ing, HashMap<std::string, std::vector<std::string>>& chaUp )
{
    const auto followable = []( const Reference& r ) noexcept
    {
        return isTypeAliasRecord( r ) && !fieldTypeWrittenInStd( r ) && !r.recvVar.empty() && !r.calleeName.empty();
    };
    const auto siteKey = []( std::string& key, std::uint32_t fileId, std::uint32_t line, std::string_view name )
    {
        key.assign( std::to_string( fileId ) ).push_back( ':' );
        key.append( std::to_string( line ) ).push_back( ':' );
        key.append( name );
    };
    std::vector<std::uint32_t> aliasRefs;
    HashMap<std::string, char> aliasSites;
    HashMap<std::string, char> aliasNames;
    std::string                key;
    for( std::uint32_t refIndex = 0; refIndex < ing.references.size(); ++refIndex )
    {
        if( const Reference& r = ing.references[ refIndex ]; followable( r ) )
        {
            aliasRefs.push_back( refIndex );
            siteKey( key, r.fileId, r.line, r.recvVar );
            aliasSites.try_emplace( key, '\0' );
            aliasNames.try_emplace( r.recvVar, '\0' );
        }
    }
    HashMap<std::string, char> realClassNames;   // alias names some class-like symbol at a non-alias site also carries
    for( const Symbol& s : ing.symbols )
    {
        const bool classLike = s.kind == SymKind::Class || isStructOrNamedType( s.kind ) || s.kind == SymKind::Interface;
        if( classLike && aliasNames.find( s.name ) != aliasNames.end() )
        {
            siteKey( key, s.fileId, s.line, s.name );
            if( aliasSites.find( key ) == aliasSites.end() )
            {
                realClassNames.try_emplace( s.name, '\0' );
            }
        }
    }
    for( std::uint32_t refIndex : aliasRefs )
    {
        if( const Reference& r = ing.references[ refIndex ]; realClassNames.find( r.recvVar ) == realClassNames.end() )
        {
            chaUp[ r.recvVar ].push_back( r.calleeName );   // the caller sorts and dedups every adjacency list
        }
    }
}

// Every Class/Struct/Interface NAME in the corpus: Rule 2c's receiver-token test (Narrower::rule2cClassNameRecv) and the
// assignment guard below. Names carry no namespace, so this answers "some class is called that", never which one.
// A Ruby MODULE joins that set. It is a receiver of class methods exactly as a class is (`Util.format`, the service-object
// idiom), and `@definition.module` maps to SymKind::Other (ingest_crawl.h::defKind) for every language rather than to a
// kind of its own. Restricted to Ruby because there the implication runs both ways: queries/ruby/tags.scm emits class,
// module, method and constant, and the other three have kinds of their own, so a Ruby SymKind::Other symbol IS a module.
// test/rubyrecvnarrowcheck.sh.
inline HashMap<std::string, char> classNameSet( const IngestResult& ing )
{
    HashMap<std::string, char> classNames;
    classNames.reserve( ing.symbols.size() / 8 + 1 );
    for( const Symbol& s : ing.symbols )
    {
        const bool rubyModule = ( s.lang == Lang::Ruby && s.kind == SymKind::Other );
        if( s.kind == SymKind::Class || isStructOrNamedType( s.kind ) || s.kind == SymKind::Interface || rubyModule )
        {
            classNames.try_emplace( s.name, '\0' );
        }
    }
    return classNames;
}

// Rule 2's assignment guard (test/narrowcheck.sh arms 44-51): whether a Type record a C++ ASSIGNMENT emitted names no class.
// `x = f( … )` records the callee's last name as x's type (ingest_binds.h assignedTypeOf), because a constructor call and
// a function call are one grammar node: `t = llvm::cast<Target>( y )` recorded `cast`, `t = makeTarget( y )` recorded
// `makeTarget`. An assignment declares nothing, so such a name is no fact about the variable, and every reader of the
// record drops it — buildGraph's flat varType table and collectFieldUseSites' table, where it tombstoned the declaration's
// written `Target* t` (a lost narrow, a lost field pin). The local-name set keeps it: localNameEvidence marks an assignment
// bound but not declared, so Rule 2b no longer reads a MEMBER assigned from a call as a local, while Rule 2c still reads the
// name as a variable (integration/train-5 joined the two). A DECLARATION's callee-read name is kept: that
// declaration exists with a type nothing recorded, and its conflict with a sibling declaration of the name is the tombstone
// that keeps one block's type off the other block's calls (arm 48). An assignment from a class keeps its record, conflict
// included (arm 47). The lexical table (buildScopedRecvDecls) never attaches an assignment's record: no declaration shares
// its byte.
inline bool assignmentNamesNoClass( const Binding& b, const HashMap<std::string, char>& classNames )
{
    return b.isFromAssignment && classNames.find( b.typeName ) == classNames.end();
}

// The VALUE of buildFieldNarrowTables' localNameSet (graph.h): the evidence one "<fromSymbol>#<var>" key holds, OR-ed over its
// binding records (test/fieldnarrowcheck.sh arm v). Its readers ask two different questions, and an assignment answers only
// one. Rule 2c and the Phase 5 external veto ask whether the name is a VARIABLE in that definition, and any record says so:
// `Widget = makePane();` proves `Widget` is no class. Rule 2b asks whether a LOCAL hides a member of the enclosing class, and
// only a declaration introduces one: `OutputFile = std::make_unique<ToolOutputFile>( … );` inside a method assigns the member,
// yet ingest records it — a Type record naming the callee (ingest_binds.h's assignment arm), an L3 FnAssign for `x = other`,
// a clobber tombstone for `x = nullptr` — and counting those refused the member's declared type. Every local-declaring shape
// emits VarDecl (a block or condition declaration, a parameter, a range-for variable, a structured binding, a catch parameter,
// a lambda parameter or capture) or ParamType, and FnDecl is a declaration too: the misparsed `void (*fn)() = &f;` has no VarDecl.
// One declaration still records none: a direct-initialised local whose arguments are plain names, `Foo x( a, b );`, which the
// grammar reads as a function declarator — a call inside its scope takes the member's type (fieldnarrowcheck arm v4, a floor).
inline constexpr char kLocalNameBound    = 1;   // some binding record names the variable
inline constexpr char kLocalNameDeclared = 2;   // a declaration record does
inline constexpr char kLocalNameImport   = 4;   // RULE3-MEMBER-GUARD fix 4: a def-scoped import does (Python `def f(): from a import conv`)
// does local evidence `e` bind the name some other way than a def-scoped import alone (a parameter, an assignment, a loop target…):
// then it hides the module's import of the name. 0 (no local binding) hides nothing.
inline constexpr bool localHidesImport( char e ) noexcept
{
    return e != 0 && ( ( e & kLocalNameImport ) == 0 || ( e & kLocalNameDeclared ) != 0 );
}

inline char localNameEvidence( LocalBindKind kind ) noexcept
{
    const bool declares = kind == LocalBindKind::VarDecl || kind == LocalBindKind::ParamType || kind == LocalBindKind::FnDecl;
    return char( ( declares ? kLocalNameBound | kLocalNameDeclared : kLocalNameBound ) | ( kind == LocalBindKind::Import ? kLocalNameImport : 0 ) );
}

// One entry of Rule 2's FLAT per-function type table (buildGraph's varType) and of Rule 2b's "Class#field" table
// (buildFieldNarrowTables): the declared type name — "" is a TOMBSTONE, an ambiguous or `std::`-typed name that never
// narrows — whether a declaration wrote that type QUALIFIED, the fact prov="final-segment" discloses
// (Narrower::finalSegmentTypeAt for a parameter or local, Narrower::fieldFinalSegmentAt for a field), and, for a field only,
// whether the type is the POINTEE of a std smart pointer member, which a call reaches through `->` alone (test/fieldnarrowcheck.sh
// arm p): `w_.reset()` on `std::unique_ptr<Widget> w_;` is the smart pointer's own member, never Widget::reset.
struct FlatRecvType
{
    std::string type;
    bool        writtenQualified = false;
    bool        arrowOnly        = false;
};

// Lane iface-peel (LangFacts::aliasPeelsSmartPointer): the class a C++ MEMBER written as a smart-pointer ALIAS reaches through `->` —
// `using FilterSharedPtr = std::shared_ptr<Filter>;` / `typedef std::unique_ptr<Filter> FilterPtr;` (the alias record's memberCtor /
// memberVia, ingest_relations.h emitTypeAlias), through plain aliases (`using Handle = FilterSharedPtr;`). FlatRecvType: `type` the
// pointee's last name, `writtenQualified` whether it was written with a namespace, `arrowOnly` always (a `.` reaches the pointer).
//
// SCOPE (fix round 1). An alias is found as C++ finds a type name written at the member, never by its bare name repo-wide. The
// lexical scope of the alias record and of the member record is ingest's (model.h kAnonScopeElement: namespaces and classes, outermost
// first):
//   * a QUALIFIED member (`Http::FilterSharedPtr`) reaches the aliases declared in a scope whose innermost name is that qualifier;
//   * an UNQUALIFIED member reaches the aliases of its lexical chain, innermost first — its own class, the enclosing classes and
//     namespaces, the global scope; the first level that declares the name decides; an anonymous namespace's aliases are visible
//     in their own file only;
//   * a TEMPLATE PARAMETER of the spelling is no alias at all (kTemplateParamMemberType, marked at ingest), and a member inside a
//     function body has no scope this index models (kLocalScope): both keep the base reading, as does a name some class declares
//     as a member alias when the member sits in a class (a base class may supply it).
// FLOORS (the base reading is kept, never a wrong row): a using-directive is not followed (`using namespace sc;`); a using-declaration
// (`using extlib::Socket;`), a forward declaration or an enum of the alias's name in a NEARER scope than the alias is not seen
// (no binding row is read here: the C++ call-result bindings are off, model.h callResultFamilyOf), so an in-tree alias further out would be
// read there; the same-named class-like symbol guard below is the one global check.
// NO READING (the member keeps its base reading) when: the reachable aliases disagree (two same-scope aliases of one name with
// different pointees: a tie is refused, never picked); the pointee was written in `std` (`std::shared_ptr<std::string>`); the chain
// is longer than kAliasPeelDepth ALIAS DECLARATIONS or loops; the alias NAME is also a real class somewhere (a class-like symbol
// at a non-alias site, the addTypeAliasBases rule); the pointee is a CONCRETE class that has derived classes (a virtual it
// declares may be overridden, and the static type would pin the base's body: the override set stays the candidates).
// kAliasPeelDepth = 4 counts the alias declarations on the chain INCLUDING the smart-pointer alias at its end: a member may sit
// behind at most 3 plain aliases (`using V3 = V2; using V2 = V1; using V1 = V0; using V0 = std::shared_ptr<I>;`); a 4th does not peel.
inline constexpr int         kAliasPeelDepth  = 4;
inline constexpr std::size_t kAliasPeelBranch = 4;   // same-scope declarations of one name a lookup follows; more is "unknown"

// A bodyless C++ member declaration that is NO contract (train 42b T-1, rv-iface-delta2 R1): `= delete` / `= default`, a `friend`
// declaration or a member-template declaration. The declaration is read from the delimiter (`;` `{` `}`) before `from` to the first
// `;` after it. A pure virtual (`= 0`, or a macro spelling such as Envoy's `PURE`) and anything unreadable stay a contract.
inline bool bodylessIsNoContract( std::string_view text, std::uint32_t from ) noexcept
{
    const std::size_t end = from < text.size() ? text.find_first_of( ";{}", from ) : std::string_view::npos;
    if( end == std::string_view::npos || text[ end ] != ';' )
    {
        return false;
    }
    const std::size_t prev = from == 0 ? std::string_view::npos : text.find_last_of( ";{}", from - 1 );
    const std::size_t head = prev == std::string_view::npos ? 0 : prev + 1;
    std::string_view  decl = text.substr( head, end - head );
    decl                   = namesplit::trimTrailing( decl, " \t\r\n" );
    const auto word = []( std::string_view in, std::string_view w ) noexcept
    {
        for( std::size_t at = in.find( w ); at != std::string_view::npos; at = in.find( w, at + 1 ) )
        {
            if( ( at == 0 || !namesplit::isIdentChar( in[ at - 1 ] ) ) && ( at + w.size() == in.size() || !namesplit::isIdentChar( in[ at + w.size() ] ) ) )
            {
                return true;
            }
        }
        return false;
    };
    for( const std::string_view tail : { std::string_view( "delete" ), std::string_view( "default" ) } )
    {
        if( decl.ends_with( tail ) && word( decl, tail ) )
        {
            std::string_view rest = decl.substr( 0, decl.size() - tail.size() );
            rest                  = namesplit::trimTrailing( rest, " \t\r\n" );
            if( rest.ends_with( '=' ) )
            {
                return true;
            }
        }
    }
    const std::string_view lead = decl.substr( 0, decl.find( '(' ) );   // the specifiers and the name, before the parameter list
    return word( lead, "friend" ) || word( lead, "template" );
}

// CPP-PTR-ALIAS: a smart pointer's pointee as a declaration record spells a type — its last name, and its qualified text when it was
// written qualified ("" otherwise), the pair Rule 2's class identity reads (Binding::typeName / importedName)
struct WrittenPointeeText
{
    std::string type;
    std::string qualified;
};

class SmartAliasPeel
{
public:
    explicit SmartAliasPeel( const IngestResult& ing )
    {
        std::string                key;
        HashMap<std::string, char> sites;   // "file:line:alias" of every alias record (a typedef is itself a class-like symbol there)
        const auto                 siteKey = [ & ]( std::uint32_t fileId, std::uint32_t line, std::string_view name )
        {
            key.assign( std::to_string( fileId ) ).push_back( ':' );
            key.append( std::to_string( line ) ).push_back( ':' );
            key.append( name );
        };
        bool                       anyPointer = false;
        HashMap<std::string, char> declared;   // "owner\0member" of every bodyless member ('\0': a base's pure-virtual contract, '\1': no contract)
        HashMap<std::string, char> defined;    // the same key, for every member that owns a body
        for( const Reference& r : ing.references )
        {
            if( !isTypeAliasRecord( r ) || r.recvVar.empty() || !langFacts( r.lang ).aliasPeelsSmartPointer )
            {
                continue;
            }
            siteKey( r.fileId, r.line, r.recvVar );
            sites.try_emplace( key, '\0' );
            Entry e;
            e.fileId = r.fileId;
            e.scope  = Scope( r.memberRoot );
            if( !r.memberCtor().empty() )
            {
                e.kind       = r.memberVia() == "std" ? Kind::Refused : Kind::Pointer;   // `std::shared_ptr<std::string>`: no in-tree pointee
                e.pointee    = FlatRecvType{ r.memberCtor(), !r.memberVia().empty(), true };
                e.pointeeVia = r.memberVia();
                anyPointer = anyPointer || e.kind == Kind::Pointer;
            }
            else if( !fieldTypeWrittenInStd( r ) && !r.calleeName.empty() )
            {
                e.kind            = Kind::Plain;
                e.target          = r.calleeName;
                e.targetQualifier = r.qualifier;
            }
            if( e.scope.inClass() )
            {
                classScoped_.try_emplace( r.recvVar, '\0' );
            }
            byName_[ r.recvVar ].push_back( std::move( e ) );   // else Refused: `using V = std::vector<Filter>;` is no pointer
        }
        if( !anyPointer )
        {
            byName_.clear();
            return;
        }
        for( const Reference& r : ing.references )
        {
            if( r.isInherit && !r.calleeName.empty() )
            {
                bases_.try_emplace( r.calleeName, '\0' );
            }
        }
        std::uint32_t textOf = kNoFile;   // the file `text` holds: a base's bodyless members are read for a pure-specifier
        std::string   text;
        for( const Symbol& s : ing.symbols )
        {
            if( !langFacts( s.lang ).aliasPeelsSmartPointer )
            {
                continue;
            }
            if( s.kind == SymKind::Class || isStructOrNamedType( s.kind ) || s.kind == SymKind::Interface )
            {
                siteKey( s.fileId, s.line, s.name );
                if( byName_.find( s.name ) != byName_.end() && sites.find( key ) == sites.end() && !aliasDeclarationSymbol( s, ing, textOf, text ) )
                {
                    realClass_.try_emplace( s.name, '\0' );
                }
            }
            else if( ( s.kind == SymKind::Method || s.kind == SymKind::Function ) && !s.scope.empty() )
            {
                const std::string owner( scopeLastSegment( s.scope ) );
                std::string       member = owner;
                member.append( 1, '\0' ).append( s.name );
                if( s.endByte > s.sigEndByte )
                {
                    defined.try_emplace( std::move( member ), '\0' );
                    continue;
                }
                // '\0' = a contract (only a base's contract is consulted: pointeeOf); a constructor / destructor, `= delete` /
                // `= default`, a friend or a member-template declaration is none ('\1')
                bool contract = s.name != owner && !s.name.starts_with( '~' );
                if( contract && bases_.contains( owner ) )
                {
                    if( textOf != s.fileId )
                    {
                        text   = readConfigBytes( diskPath( ing, s.fileId ) );   // capped at 1 MiB: past it, read as the lane did (a contract)
                        textOf = s.fileId;
                    }
                    contract = !bodylessIsNoContract( text, s.sigStartByte );
                }
                const auto [ at, fresh ] = declared.try_emplace( std::move( member ), contract ? '\0' : '\1' );
                if( !fresh && contract )
                {
                    at->second = '\0';   // one contract overload of the name is enough
                }
            }
        }
        // A class declares a CONTRACT only through a bodyless member (a pure virtual; train 42b T-1) that has no out-of-line definition
        // (`int Base::act() { … }` in a .cc, same owner and name): a concrete base that merely declares its methods in the header,
        // or whose only bodyless member is a deleted / defaulted operator, a friend or a member template, is still concrete, so its
        // overrides stay candidates (pointeeOf).
        for( const auto& [ key, notContract ] : declared )
        {
            if( notContract == '\0' && defined.find( key ) == defined.end() )
            {
                abstract_.try_emplace( key.substr( 0, key.find( '\0' ) ), '\0' );
            }
        }
    }

    // The pointee a MEMBER (a compose record with a field name) written as an alias reaches through `->`; nullopt = the member keeps
    // its base reading.
    std::optional<FlatRecvType> pointeeOf( const Reference& member ) const
    {
        if( byName_.empty() || member.memberVia() == kTemplateParamMemberType || member.memberVia() == kPointerMemberType || realClass_.find( member.calleeName ) != realClass_.end() )
        {
            return std::nullopt;
        }
        const std::optional<std::vector<const Entry*>> hits = reach( member.calleeName, member.qualifier, member.fileId, Scope( member.memberRoot ) );
        const Entry* const                             end  = hits ? agree( *hits, 0 ) : nullptr;
        if( end == nullptr || overridablePin( *end ) )
        {
            return std::nullopt;
        }
        return end->pointee;
    }

    // CPP-PTR-ALIAS: the pointee a LOCAL or PARAMETER written as a smart-pointer alias reaches through `->` — `Event::TimerPtr t`,
    // `const CodecPtr& c` — spelled as a compose ref spells it: the pointee's last name and, when the alias wrote it qualified, its
    // qualified text (`Event::Timer`); nullopt keeps the declaration's base reading. A body has no lexical scope this index models
    // (kLocalScope), so the lookup is stricter than a member's: a QUALIFIED spelling reaches the aliases declared in a scope whose
    // innermost name is the qualifier (pointeeOf's rule); an UNQUALIFIED one reads the alias only when every visible declaration of
    // the name sits in ONE scope (two namespaces declaring `XPtr` may name two pointees — which one the body sees is unread) and no
    // class declares a member alias of the name. The refusals pointeeOf applies hold here too.
    std::optional<WrittenPointeeText> pointeeOfWritten( std::string_view name, std::string_view qualifier, std::uint32_t fileId ) const
    {
        if( byName_.empty() || name.empty() || realClass_.find( std::string( name ) ) != realClass_.end() )
        {
            return std::nullopt;
        }
        std::optional<std::vector<const Entry*>> hits;
        if( !qualifier.empty() )
        {
            hits = reach( name, qualifier, fileId, Scope() );
        }
        else if( classScoped_.find( std::string( name ) ) == classScoped_.end() )
        {
            hits = visibleInOneScope( name, fileId );
        }
        const Entry* const end = ( hits && !hits->empty() ) ? agree( *hits, 0 ) : nullptr;
        if( end == nullptr || overridablePin( *end ) )
        {
            return std::nullopt;
        }
        WrittenPointeeText out{ end->pointee.type, {} };
        if( !end->pointeeVia.empty() )
        {
            out.qualified.assign( end->pointeeVia ).append( "::" ).append( end->pointee.type );
        }
        return out;
    }

private:
    enum class Kind : std::uint8_t { Pointer, Plain, Refused };

    // INDEX-ALIAS-CONST (lane index-alias-const, CI fix): a definition that only NAMES a type is no real class, even where it
    // records no alias record (emitTypeAlias records only a plain alias of a named class): a C++ `using X = int;` /
    // `namespace L = lib;` (t="alias"), a function-type typedef (t="functype"), and a pointer typedef `typedef Bar* Ptr;`
    // (t="struct", its declaration starts with `typedef`). Before the lane none of these was a symbol, so the real-class guard
    // never saw them; counting one refused every same-named smart alias repo-wide (ifacepeelcheck B1e: scope2.h's
    // `typedef Bar* Ptr;` silenced HoldX::Ptr / HoldY::Ptr). `text` / `textOf` cache the file last read (the caller's pair).
    static bool aliasDeclarationSymbol( const Symbol& s, const IngestResult& ing, std::uint32_t& textOf, std::string& text )
    {
        if( s.kind == SymKind::Alias || s.kind == SymKind::FuncType )
        {
            return true;
        }
        if( s.kind != SymKind::Struct )
        {
            return false;
        }
        if( textOf != s.fileId )
        {
            text   = readConfigBytes( diskPath( ing, s.fileId ) );   // capped at 1 MiB: past it the symbol reads as a real class (no peel)
            textOf = s.fileId;
        }
        constexpr std::string_view kw = "typedef";
        return s.sigStartByte + kw.size() < text.size() && std::string_view( text ).substr( s.sigStartByte, kw.size() ) == kw
               && !namesplit::isIdentChar( text[ s.sigStartByte + kw.size() ] );
    }

    // a declaration's lexical scope (model.h kAnonScopeElement), read from its record's memberRoot
    struct Scope
    {
        std::vector<std::string> prefix { std::string() };   // prefix[k]: the path of the outermost k scopes (anonymous namespaces left out)
        std::vector<char>        isClass;                    // isClass[k - 1]: scope k is a class
        bool                     anon  = false;
        bool                     local = false;              // inside a function body: no scope this index models
        bool                     innerIsClass = false;       // the innermost scope is a class

        Scope() = default;
        explicit Scope( std::string_view path )
        {
            local = path == kLocalScope;
            for( std::size_t from = 0; !local && !path.empty() && from <= path.size(); )
            {
                const std::size_t cut = std::min( path.find( "::", from ), path.size() );
                std::string_view  el  = path.substr( from, cut - from );
                from                  = cut + 2;
                if( el == kAnonScopeElement )
                {
                    anon = true;
                    continue;
                }
                const bool cls = el.starts_with( '#' );
                el.remove_prefix( cls ? 1 : 0 );
                std::string next = prefix.back();
                next.append( next.empty() ? "" : "::" ).append( el );
                prefix.push_back( std::move( next ) );
                isClass.push_back( cls ? 1 : 0 );
                innerIsClass = cls;
            }
        }
        const std::string& path() const { return prefix.back(); }
        bool               inClass() const { return innerIsClass; }
        bool               anyClass() const { return std::ranges::any_of( isClass, []( char c ) { return c != 0; } ); }
    };
    struct Entry
    {
        Kind          kind   = Kind::Refused;
        std::uint32_t fileId = 0;
        FlatRecvType  pointee;                 // Pointer
        std::string   pointeeVia;              // Pointer: the namespace the pointee was written in ("" = unqualified)
        std::string   target;                  // Plain: the alias it names, and the namespace it was written in
        std::string   targetQualifier;
        Scope         scope;                   // where the declaration sits
    };

    // the declarations the name `name` written with `qualifier` in `from` (file `fileId`) reaches; nullopt = unknown (refuse)
    std::optional<std::vector<const Entry*>> reach( std::string_view name, std::string_view qualifier, std::uint32_t fileId, const Scope& from ) const
    {
        const auto all = byName_.find( std::string( name ) );
        if( all == byName_.end() )
        {
            return std::vector<const Entry*>{};
        }
        if( from.local )
        {
            return std::nullopt;
        }
        std::vector<const Entry*> hits;
        const auto                visible = [ & ]( const Entry& e ) { return !e.scope.local && ( !e.scope.anon || e.fileId == fileId ); };
        bool                      classLevel = false;
        if( !qualifier.empty() )
        {
            for( const Entry& e : all->second )
            {
                if( visible( e ) && scopeLastSegment( e.scope.path() ) == qualifier )
                {
                    hits.push_back( &e );
                }
            }
        }
        else
        {
            for( std::size_t level = from.prefix.size(); level > 0 && hits.empty(); )
            {
                const std::size_t k = --level;   // from the innermost scope out to the global one (index 0); no unsigned wrap past it
                for( const Entry& e : all->second )
                {
                    if( visible( e ) && e.scope.path() == from.prefix[ k ] )
                    {
                        hits.push_back( &e );
                    }
                }
                classLevel = !hits.empty() && k > 0 && from.isClass[ k - 1 ] != 0;
            }
            if( !hits.empty() && !classLevel && from.anyClass() && classScoped_.find( std::string( name ) ) != classScoped_.end() )
            {
                return std::nullopt;   // a base class of the member's class may declare the name
            }
        }
        return hits.size() > kAliasPeelBranch ? std::nullopt : std::optional( std::move( hits ) );
    }

    // the smart-pointer declaration (a Pointer entry) every declaration in `hits` ends at, by pointee; nullptr when none does, or
    // two name different pointees (the type, whether it was written qualified, and the namespace it was written in)
    const Entry* agree( const std::vector<const Entry*>& hits, int depth ) const
    {
        const Entry* out = nullptr;
        for( const Entry* e : hits )
        {
            const Entry* const t = follow( *e, depth );
            if( t == nullptr
                || ( out != nullptr && ( out->pointee.type != t->pointee.type || out->pointee.writtenQualified != t->pointee.writtenQualified || out->pointeeVia != t->pointeeVia ) ) )
            {
                return nullptr;
            }
            out = t;
        }
        return out;
    }

    // `e` is the (depth + 1)-th alias declaration of its chain; the Pointer entry the chain ends at
    const Entry* follow( const Entry& e, int depth ) const
    {
        if( e.kind == Kind::Pointer )
        {
            return &e;
        }
        if( e.kind != Kind::Plain || depth + 2 > kAliasPeelDepth || realClass_.find( e.target ) != realClass_.end() )
        {
            return nullptr;   // a refusal, or past the cap (a loop ends here too)
        }
        const std::optional<std::vector<const Entry*>> next = reach( e.target, e.targetQualifier, e.fileId, e.scope );
        return next ? agree( *next, depth + 1 ) : nullptr;
    }

    // a concrete pointee with derived classes: a virtual it declares may be overridden, so the static type would pin the base's body
    bool overridablePin( const Entry& end ) const
    {
        return bases_.find( end.pointee.type ) != bases_.end() && abstract_.find( end.pointee.type ) == abstract_.end();
    }

    // CPP-PTR-ALIAS: every visible declaration of `name` (an anonymous namespace's in its own file only, none inside a body) when they
    // all sit in one scope; nullopt when two scopes declare it (a body's lookup scope is unread), more than kAliasPeelBranch do, or none
    std::optional<std::vector<const Entry*>> visibleInOneScope( std::string_view name, std::uint32_t fileId ) const
    {
        const auto all = byName_.find( std::string( name ) );
        if( all == byName_.end() )
        {
            return std::nullopt;
        }
        std::vector<const Entry*> hits;
        for( const Entry& e : all->second )
        {
            if( e.scope.local || ( e.scope.anon && e.fileId != fileId ) )
            {
                continue;
            }
            if( !hits.empty() && ( hits.front()->scope.path() != e.scope.path() || hits.front()->scope.anon != e.scope.anon ) )
            {
                return std::nullopt;
            }
            hits.push_back( &e );
        }
        return ( hits.empty() || hits.size() > kAliasPeelBranch ) ? std::nullopt : std::optional( std::move( hits ) );
    }

    HashMap<std::string, std::vector<Entry>> byName_;       // alias name → its declarations
    HashMap<std::string, char>               realClass_;    // alias names that are also a class-like symbol at a non-alias site
    HashMap<std::string, char>               classScoped_;  // alias names some class declares as a member
    HashMap<std::string, char>               bases_;        // every class name written as a base
    HashMap<std::string, char>               abstract_;     // every class name that declares a contract: a bodyless member that is no constructor / destructor and has no out-of-line definition
};

// fold one declared type into a flat table: the first type wins, a different later type tombstones, and an agreeing
// declaration that wrote it qualified marks the entry. `type` is "" for a refused (`std::`) type, which tombstones too. A type
// reached through `->` alone (`arrowOnly`) and the same type reached as the member itself are different facts, and tombstone too.
inline void recordFlatRecvTypeFact( HashMap<std::string, FlatRecvType>& table, const std::string& key, std::string_view type, bool writtenQualified,
                                    bool arrowOnly = false )
{
    const auto [ it, inserted ] = table.try_emplace( key );
    if( inserted )
    {
        it->second.type.assign( type );
        it->second.writtenQualified = writtenQualified;
        it->second.arrowOnly        = arrowOnly;
    }
    else if( !it->second.type.empty() && ( it->second.type != type || it->second.arrowOnly != arrowOnly ) )
    {
        it->second.type.clear();   // conflicting types for one name in one scope → tombstone (never narrow on it)
    }
    else
    {
        it->second.writtenQualified = it->second.writtenQualified || writtenQualified;
    }
}

// fold one Type binding into a flat table (buildGraph's varType; also collectFieldUseSites' Type+ParamType table): the first type wins, a different later type or a `std::` one tombstones
inline void recordFlatRecvType( HashMap<std::string, FlatRecvType>& table, const std::string& key, const Binding& b )
{
    recordFlatRecvTypeFact( table, key, namesStdType( b.importedName ) ? std::string_view{} : std::string_view( b.typeName ), !b.importedName.empty() );
}

// what Rule 2 and CHA-lite read for one named receiver at one site: its type name ("" = none), whether the declaration
// that decided it wrote the type QUALIFIED — a match on the final segment alone, whose qualifier nothing checked — and, for
// Rule 2's class identity, that declaration's typed record when the lexical table decided it (nullptr on the flat table)
struct RecvVarType
{
    std::string_view name;
    bool             writtenQualified = false;
    const Binding*   declared         = nullptr;
    const WrittenPointeeText* pointee = nullptr;   // CPP-PTR-ALIAS: `declared` is a smart pointer and `name` its pointee (`->`)
};

// EDGE-FLAGS (speed audit card 6, mem-audit-fable-1111): what the sites that committed one (from, to) edge said about it, one bit
// each, ORed over those sites into buildGraph's edge accumulator (graph.h EdgeAcc::marks) — nine per-edge key tables before
// (one hash insert per mark per site, one lookup per mark per flattened edge, all alive through the CSR build).
enum EdgeMark : std::uint8_t
{
    kEdgeMarkSplit        = 1u << 0,   // C1: an ARM of a k-way split the resolver could not choose between (prov="split")
    kEdgeMarkBinding      = 1u << 1,   // A4-R5: resolved via an FFI alias (prov="binding")
    kEdgeMarkImport       = 1u << 2,   // an ES named-import binding pinned it (prov="import")
    kEdgeMarkFinalSegment = 1u << 3,   // a receiver's QUALIFIED written type chose it by its last name alone (prov="final-segment")
    kEdgeMarkImplOnly     = 1u << 4,   // lane L6: EVERY committing site was a one-implementor dispatch (via="impl"); the first site
                                       // sets it, any site of another kind clears it for good
    kEdgeMarkProven       = 1u << 5,   // FE-B: some site bound it WITH evidence; without it every site was name-only (kEdgeName)
    kEdgeMarkLink         = 1u << 6,   // a markdown link bound it (kEdgeLink)
    kEdgeMarkAnchorMiss   = 1u << 7,   // … whose slug named no heading, so the target is the file node (anchor="missing")
};
inline constexpr std::uint8_t kEdgeMarksProv = kEdgeMarkSplit | kEdgeMarkBinding | kEdgeMarkImport | kEdgeMarkFinalSegment;

// The provenance value of one resolved edge (Graph::outProv; graph.h provLabel spells it) from its marks. The precedence is
// deliberate: scip PINS an edge (precise); binding and import NAME the mechanism that resolved it; split says the resolver could
// not choose; impl (lane L6) that the one implementor in the tree of the receiver's interface owns the callee; final-segment says
// it chose by a qualified written type's last name alone (test/narrowcheck.sh arm 25). prov= is single-valued and a symbol's amb=
// counts a split arm either way, so nothing is lost by the ordering. 0 = a uniquely resolved name-based edge, which no emitter writes.
inline std::uint8_t edgeProvenance( bool scipPrecise, std::uint8_t marks ) noexcept
{
    if( scipPrecise )
    {
        return 1u;
    }
    if( ( marks & kEdgeMarkBinding ) != 0 )
    {
        return 2u;
    }
    if( ( marks & kEdgeMarkImport ) != 0 )
    {
        return 4u;
    }
    if( ( marks & kEdgeMarkSplit ) != 0 )
    {
        return 3u;
    }
    if( ( marks & kEdgeMarkImplOnly ) != 0 )
    {
        return 6u;   // lane L6: graph.h kProvImpl, via="impl" — only when no other kind of site committed the edge
    }
    return ( marks & kEdgeMarkFinalSegment ) != 0 ? 5u : 0u;
}

// P2-D Rule 2, PARAMETER receivers (2026-09-16, test/narrowcheck.sh arms 7-18): one DECLARATION of a receiver
// name inside one definition — the scope its VarDecl record covers and the written type its Type/ParamType
// record carries, joined on the record position the two share (Binding::startByte).
// buildScopedRecvDecls (below) builds the table; Narrower::recvVarTypeName reads it.
struct ScopedRecvDecl
{
    std::uint32_t declByte;      // Binding::startByte of the declaration's records
    std::uint32_t spanStart;     // the VarDecl span: where the name denotes THIS declaration
    std::uint32_t spanEnd;
    std::uint32_t typeBinding;   // index into ing.bindings of the typed record, or one of the two sentinels below
};
static_assert( std::is_trivially_copyable_v<ScopedRecvDecl> && sizeof( ScopedRecvDecl ) == 16, "four u32 — an rw::svector element" );
inline constexpr std::uint32_t kRecvDeclUntyped    = 0xFFFFFFFFu;   // no typed record at this declaration (`auto`, a capture)
inline constexpr std::uint32_t kRecvDeclConflicted = 0xFFFFFFFEu;   // two typed records disagree — never narrows

// the lexical table and the bindings its typeBinding indices point into, held together so they cannot be paired wrong
struct ScopedRecvDecls
{
    // "<fromSymbol>#<var>" → that name's declarations in the definition, in declaration-byte order. Holds ONLY names
    // with at least one ParamType record; every other name keeps the flat varType table, byte-identical.
    HashMap<std::string, rw::SmallVec<ScopedRecvDecl, 1>> byName;
    const std::vector<Binding>*                           bindings = nullptr;
    // CPP-PTR-ALIAS: binding index → the pointee `->` reaches when the declaration's written type is a std smart pointer or an
    // alias of one (graph.h smartPointeesOfBindings). Each such Type record's name is in byName too, so it is answered lexically.
    const HashMap<std::uint32_t, WrittenPointeeText>*     arrowPointee = nullptr;
};

// ── P2-D Rule 2 PARAMETER receivers: building the lexical declaration table (2026-09-16, test/narrowcheck.sh arms 7-18) ──
// A ParamType record — a definition or lambda parameter, a typed range-for variable, a reference local — was read
// by the field use-site index alone, so `int Decoy::plainCaller( Target& other ) { return other.pick( 1 ); }` fell
// through Rule 2 and the S6-C locality tie-break handed the site to Decoy::pick: one precise wrong edge, no amb=.
// It cannot simply join the flat per-definition varType table: every one of those shapes is scoped narrower than
// the definition or can be hidden by a nested redeclaration, and the naive fold was MEASURED to mint three precise
// wrong edges on the gate fixture (arms 12-14: a range-for variable's type reaching a later `auto` loop of the same
// name, a same-named field read after the loop, and a parameter hidden by an untyped loop variable). So for every
// name with a ParamType record, this lists ALL its declarations in the definition — each VarDecl with its scope
// span — and attaches each Type/ParamType record to the declaration whose VarDecl shares its record position;
// Narrower::recvVarTypeName asks which one is innermost at the call site, and narrows on its type unless the type was
// written in namespace `std` — a written type is its final segment alone, and a parameter's is often a library container
// (`const std::map<K, V>&`) whose name an unrelated in-repo class shares (namesStdType above, arm 17; the qualified
// text rides Binding::importedName). A typed record with no VarDecl at its
// position (a shape the shadow capture refuses) types nothing: a lost narrow, never a wrong one. Names with no
// ParamType record are absent and keep the flat varType answer, byte-identically. Deterministic: ing.bindings is
// totally ordered, lists are appended in that order, and nothing iterates the map into output.
inline void attachRecvDeclType( ScopedRecvDecl& decl, std::uint32_t bindIndex, const std::vector<Binding>& bindings ) noexcept
{
    if( decl.typeBinding == kRecvDeclUntyped )
    {
        decl.typeBinding = bindIndex;
    }
    else if( decl.typeBinding != kRecvDeclConflicted && bindings[ decl.typeBinding ].typeName != bindings[ bindIndex ].typeName )
    {
        decl.typeBinding = kRecvDeclConflicted;   // one declaration, two written types — trust neither
    }
}

// a binding record the lexical table can key: attributed to a definition, naming a variable
inline bool isScopedBindRecord( const Binding& b ) noexcept
{
    return b.fromSymbol != kNoNode && !b.var.empty();
}

// the names the table covers: every "<fromSymbol>#<var>" with a ParamType record, or (CPP-PTR-ALIAS) a Type record whose written
// smart-pointer type reaches a pointee (ScopedRecvDecls::arrowPointee: a local is then read at its declaration's scope too)
inline void addParamTypedNames( const IngestResult& ing, ScopedRecvDecls& table, std::string& key )
{
    const auto covered = [ & ]( const Binding& b, std::uint32_t index )
    {
        return isScopedBindRecord( b )
            && ( b.kind == LocalBindKind::ParamType || ( b.kind == LocalBindKind::Type && table.arrowPointee != nullptr && table.arrowPointee->contains( index ) ) );
    };
    std::size_t n = 0;
    for( std::uint32_t index = 0; index < std::uint32_t( ing.bindings.size() ); ++index )
    {
        n += covered( ing.bindings[ index ], index ) ? 1 : 0;
    }
    table.byName.reserve( n );
    for( std::uint32_t index = 0; index < std::uint32_t( ing.bindings.size() ); ++index )
    {
        const Binding& b = ing.bindings[ index ];
        if( covered( b, index ) )
        {
            buildShadowKey( key, b.fromSymbol, b.var );
            table.byName.try_emplace( key );
        }
    }
}

// every declaration of those names: the VarDecl records, in (file, byte) order — an exact repeat of the previous one
// (the same declaration captured twice) is dropped, or it would tie with itself and refuse the site
inline void addRecvDeclScopes( const IngestResult& ing, ScopedRecvDecls& table, std::string& key )
{
    for( const Binding& b : ing.bindings )
    {
        if( b.kind != LocalBindKind::VarDecl || !isScopedBindRecord( b ) )
        {
            continue;
        }
        buildShadowKey( key, b.fromSymbol, b.var );
        const auto it = table.byName.find( key );
        if( it == table.byName.end() )
        {
            continue;
        }
        const ScopedRecvDecl decl{ b.startByte, b.spanStart, b.spanEnd, kRecvDeclUntyped };
        const bool repeat = !it->second.empty() && it->second.back().declByte == decl.declByte && it->second.back().spanStart == decl.spanStart
                         && it->second.back().spanEnd == decl.spanEnd;
        if( !repeat )
        {
            it->second.push_back( decl );
        }
    }
}

// each written type onto the declaration that shares its record position
inline void attachRecvDeclTypes( const IngestResult& ing, ScopedRecvDecls& table, std::string& key )
{
    for( std::uint32_t bindIndex = 0; bindIndex < std::uint32_t( ing.bindings.size() ); ++bindIndex )
    {
        const Binding& b = ing.bindings[ bindIndex ];
        if( ( b.kind != LocalBindKind::Type && b.kind != LocalBindKind::ParamType ) || !isScopedBindRecord( b ) || b.typeName.empty() )
        {
            continue;
        }
        buildShadowKey( key, b.fromSymbol, b.var );
        const auto it = table.byName.find( key );
        if( it == table.byName.end() )
        {
            continue;
        }
        for( ScopedRecvDecl& decl : it->second )
        {
            if( decl.declByte == b.startByte ) { attachRecvDeclType( decl, bindIndex, ing.bindings ); }
        }
    }
}

inline ScopedRecvDecls buildScopedRecvDecls( const IngestResult& ing, const HashMap<std::uint32_t, WrittenPointeeText>* arrowPointee = nullptr )
{
    PROFILE_SCOPE_DESCRIBE( "buildGraph/2j: Rule-2 lexical receiver declarations" );
    ASSUME( ing.bindings.size() < kRecvDeclConflicted );   // typeBinding indices stay clear of the two sentinels
    ScopedRecvDecls table;
    table.bindings     = &ing.bindings;
    table.arrowPointee = ( arrowPointee != nullptr && !arrowPointee->empty() ) ? arrowPointee : nullptr;
    std::string key;
    addParamTypedNames( ing, table, key );
    if( !table.byName.empty() )
    {
        addRecvDeclScopes( ing, table, key );
        attachRecvDeclTypes( ing, table, key );
    }
    return table;
}

// ── using-declaration re-exports — built once per buildGraph, consumed via Narrower::ownMethodSet (the type-side
// probe Rules 2b/2c and Rule 1's base walk share). "Class::m" → the sorted, deduped names of the classes a class-scope
// `using Base::m;` names for `m`. In C++ a class's own `m` HIDES every base `m`; the using-declaration puts the named
// base's members into the class's own scope (clang's CGNonTrivialStruct.cpp: `using StructVisitor<Derived>::asDerived;`
// in a class whose two bases both define asDerived). ownMethodSet reads it only for a class with no `m` of its own.
// The facts are the import refs the tags pass already mints (queries/cpp/tags.scm using_declaration → RefRole::Import): one whose enclosing symbol is a Class/Struct sits
// at class scope. The key is that class's NAME — the scope string its methods carry — so it is byte-identical to the
// canonByName key of the class's own `m`. The qualifier is the IMMEDIATE scope (ingest's re-split) and loses its
// template arguments here, where the 2-segment spelling `using Base<T>::m;` still carries them. An inheriting
// constructor `using Base::Base;` records nothing: no member call names it. RESOLVE-stage only — every input is a
// field the cache already stores. Deterministic: pure function of ing.references; each list sorted and deduped.
inline HashMap<std::string, std::vector<std::string>> buildUsingReexports( const IngestResult& ing )
{
    PROFILE_SCOPE_DESCRIBE( "buildGraph/2k: using-declaration re-exports" );
    HashMap<std::string, std::vector<std::string>> reexports;
    std::string                                    key;   // reused "Class::m" buffer
    for( const Reference& ur : ing.references )
    {
        if( ur.role != RefRole::Import || ur.fromSymbol == kNoNode || ur.qualifier.empty() || ( ur.lang != Lang::Cpp && ur.lang != Lang::ObjC ) )
        {
            continue;
        }
        const Symbol& cls = ing.symbols[ ur.fromSymbol ];
        const std::string_view base = namesplit::stripTemplateArgs( ur.qualifier );
        if( ( cls.kind != SymKind::Class && !isStructOrNamedType( cls.kind ) ) || base.empty() || base == ur.calleeName || base == cls.name )
        {
            continue;   // not at class scope, an inheriting constructor, or a class naming itself
        }
        key.clear();
        key.append( cls.name ).append( "::" ).append( ur.calleeName );
        reexports[ key ].emplace_back( base );
    }
    for( auto& [ k, bases ] : reexports )
    {
        rw::sortutil::sortUnique( bases );
    }
    return reexports;
}

// S6-C's ranking key for one candidate: sharedLocality doubled, plus one when a BARE or `this->` call's candidate is
// declared in the caller's OWN scope rather than in a scope nested inside it. Both share the caller's whole
// `path::Scope::` prefix, so counting segments ties `Outer::start` with `Outer::Inner::start` for a `start()` written in
// `Outer::operator=`; but a nested class's non-static member needs an object, so the bare call names Outer's. The
// bonus never separates candidates the segment count already ranks, never applies to an explicit receiver (whose
// type, not the enclosing scope, decides), and never fires when either id's NAME holds `::` (a conversion operator's
// type) — that case keeps the plain tie. test/cpptmplscopecheck.sh §6. `shareCap` is receiverLocalityCap's limit on the
// shared credit (an untyped NamedVar receiver stops at the caller's file segment); it binds only a receiver the bonus
// never applies to, so the two rules cannot meet on one call.
inline std::size_t localityRank( std::string_view caller, std::string_view cand, bool lexicalCall, std::size_t shareCap ) noexcept
{
    const std::size_t shared   = std::min( sharedLocality( caller, cand ), shareCap );
    const std::size_t scopeEnd = caller.rfind( "::" );
    const bool        ownScope = lexicalCall && scopeEnd != std::string_view::npos && shared == scopeEnd + 2
                              && cand.find( "::", shared ) == std::string_view::npos;
    return 2 * shared + ( ownScope ? 1u : 0u );
}

// The FAMILY key of a C++ template-id scope: `Traits<int>` + `encode` → "Traits::encode" written into `key`, true;
// false with `key` untouched for a scope that is not a template-id. Ingest keys a primary template's out-of-line
// member by the bare template name and a specialization by its canonical template-id (ingest_names.h), so the family
// of `Traits::encode` is the defs keyed by it plus every specialization def whose own family key it is.
inline bool appendTemplateFamilyKey( std::string& key, std::string_view scope, std::string_view name )
{
    if( scope.empty() || scope.back() != '>' )
    {
        return false;
    }
    const std::string_view family = namesplit::stripTemplateArgs( scope );
    if( family.empty() || family.size() == scope.size() )
    {
        return false;
    }
    key.clear();
    key.append( family ).append( "::" ).append( name );
    return true;
}

// ── P2-D Rule 2 CLASS IDENTITY (2026-09-16, test/narrowcheck.sh arms 25-34) ──────────────────────────────────────────
// Rule 2 keys a receiver's type by its final class-name segment, and a NESTED class keeps only that segment in its
// scope: `SkipList<Key, Comparator>::Iterator::key` and a namespace-level `Iterator`'s methods share the key
// `Iterator::key`. Measured on rocksdb @ 0e2801ac3: a call through `Iterator* it` — an abstract interface whose methods
// are pure-virtual DECLARATIONS, never in the definitions-only canonByName — narrowed onto the five unrelated nested
// `Iterator` classes in memtable/ that define `key`, and none was right. This index restores the class identity the key
// dropped, from facts ingest already has: byte spans (a class inside another class's span is nested in it), the scope a
// member names, the inherit references, the include targets and the namespace scopes of non-members. IdentityNarrower
// below reads it for Rule 2. C-family only (C, C++, ObjC): every other language keeps unknown owners and an unchanged answer.
// FLOORS, stated: namespaces are evidence, not a model (a same-named class in another namespace the caller also includes
// stays a candidate); a nested class's out-of-line member defined in a different FILE than the class has no known owner;
// a base the inherit reference records only by its final segment (`public Outer::Iterator`) is judged by nesting alone;
// a type alias is kept rather than read through.
using ChaUpNames = HashMap<std::string, std::vector<std::string>>;

struct ClassIdentity
{
    struct FlatQualifier
    {
        std::string text;             // the written type WHOLE when qualified, "" when written bare
        bool        conflicting = false;
    };
    const std::vector<Symbol>*                            symbols = nullptr;
    const std::vector<std::string>*                       files   = nullptr;
    std::vector<NodeId>                                   enclosingClass;   // class id → innermost enclosing class, kNoNode at namespace scope
    std::vector<NodeId>                                   ownerClass;       // member id → the class that owns it, kNoNode when unknown
    std::vector<std::uint8_t>                             ownerAmbiguous;   // 1: an out-of-line member whose file holds SEVERAL classes of its scope's name
    HashMap<std::string, rw::SmallVec<NodeId, 2>>         classesByName;    // C-family class DEFINITIONS by name, in id order
    HashMap<std::string, rw::SmallVec<NodeId, 2>>         nestedByName;     // the NESTED ones among them, by name
    HashMap<std::string, rw::SmallVec<NodeId, 4>>         realDown;         // base NAME → derived class ids, namesake edges excluded
    HashMap<NodeId, std::vector<std::string_view>>        realUp;           // derived class id → base names (views into ing.references)
    HashMap<std::string, char>                            declared;         // "Scope::name" of a C-family member DECLARATION (no body)
    HashMap<std::string, char>                            declaredIn;       // "<classId>#<name>" of a bodiless member inside that class's span (bodilessMembersByClass)
    HashMap<std::string, rw::SmallVec<NodeId, 2>>         specializationDefs; // "Template::name" → definitions scoped to a template-id of that class
    HashMap<std::string, char>                            fileNamespaces;   // "<fileId>#<ns>": the file defines a non-member under namespace scope ns
    std::vector<std::vector<std::string_view>>            namespacesOfFile; // the same evidence per file id (views into Symbol::scope)
    struct IncludeTarget
    {
        std::uint32_t    fileId;
        std::string_view target;   // as written (a view into ing.includes)
    };
    std::vector<IncludeTarget>                            includeTargets;   // every direct #include, ordered by including file
    HashMap<std::string, FlatQualifier>                   flatQualifier;    // "<fromSymbol>#var" → the flat-table records' written qualifier
};

// the positions of the last two top-level `::` separators of a qualified name; template arguments are skipped by bracket
// depth, so a `::` inside them (`Map<std::string>::Iterator`) is never a boundary. npos where there is none.
inline std::pair<std::size_t, std::size_t> lastTwoTopLevelSeparators( std::string_view qualified ) noexcept
{
    std::size_t prevSep = std::string_view::npos;
    std::size_t lastSep = std::string_view::npos;
    int         depth   = 0;
    for( std::size_t i = 0; i + 1 < qualified.size(); ++i )
    {
        const char c = qualified[ i ];
        depth += ( c == '<' ) ? 1 : ( ( c == '>' && depth > 0 ) ? -1 : 0 );
        if( depth == 0 && c == ':' && qualified[ i + 1 ] == ':' )
        {
            prevSep = lastSep;
            lastSep = i++;
        }
    }
    return { prevSep, lastSep };
}

// the class a written qualifier's LAST segment names: `Skip::Iterator` → `Skip`, `SkipList<Key, Comparator>::Iterator` →
// `SkipList`, `ns::Outer::Iterator` → `Outer`; "" for a bare name
inline std::string_view qualifierOuterName( std::string_view qualified ) noexcept
{
    const auto [ prevSep, lastSep ] = lastTwoTopLevelSeparators( qualified );
    if( lastSep == std::string_view::npos )
    {
        return {};
    }
    const std::size_t start = ( prevSep == std::string_view::npos ) ? 0 : prevSep + 2;
    const std::string_view outer = qualified.substr( start, lastSep - start );
    return trimWs( outer.substr( 0, std::min( outer.size(), outer.find( '<' ) ) ) );
}

// NAMESAKE-MEMO (lane M1 2026-11-18): addRealInheritance asks derivesFromName( O, N ) — does class NAME O reach class NAME N
// within 12 chaUp steps? — for every nested candidate of every inherit reference. It was a function: a breadth-first walk
// with NO visited set, so every level appended every base of every frontier name, duplicates included, and where names fan
// out (one `Impl` / `Base` name merging the bases of every same-named class) the frontier grew as the PRODUCT of the
// fan-outs; a plain llvm-project map climbed past 149 GB in it. The answer is a pure function of O (chaUp is fixed for the
// loop), so each distinct outer name now walks once, through IdentityNarrower::collectAncestorNames (each name entered once,
// at its shortest distance: the same "within 12 steps"), and every probe is one set lookup. Keys and set members are views
// into ing.symbols names and chaUp's base strings, both held still for the loop. The counters feed RIPWIRE_STATS's
// `[mem] cha_walk` line (test/namewalkcheck.sh) and never reach output.
struct NamesakeWalk
{
    HashMap<std::string_view, HashSet<std::string_view>> ancestorsOf;
    std::size_t                                           probes   = 0;   // derives-from questions asked (of every candidate: order-free)
    std::size_t                                           walks    = 0;   // distinct outer names walked
    std::size_t                                           pushes   = 0;   // names those walks entered
    std::size_t                                           namesake = 0;   // inherit edges judged namesakes

    // derivesFromName( outerName, base ) — does class NAME outerName reach class NAME base within 12 chaUp steps? — as one
    // set probe once outerName has been walked (defined after IdentityNarrower, whose visited walk it shares)
    bool derives( std::string_view outerName, std::string_view base, const ChaUpNames& chaUp );
};

// a class DEFINITION only: a forward declaration (`class Iterator;`, five at rocksdb's namespace scope) names no class body,
// and counted as one it made every bare `Iterator` look like several namesakes
inline void addClassDefinitions( const IngestResult& ing, ClassIdentity& ids )
{
    for( const Symbol& s : ing.symbols )
    {
        if( extent::inSet( extent::kHeadRuleLangs, s.lang ) && extent::inSet( extent::kExtentClassKinds, s.kind ) && isDefinitionNotDeclaration( s ) )
        {
            ids.classesByName[ s.name ].push_back( s.id );
        }
    }
}

// the member DECLARATIONS ("Scope::name", bodiless) and each file's namespace evidence: a scope no class carries is a namespace
inline void addDeclarationsAndNamespaces( const IngestResult& ing, ClassIdentity& ids )
{
    std::string key;
    for( const Symbol& s : ing.symbols )
    {
        if( !extent::inSet( extent::kHeadRuleLangs, s.lang ) || extent::inSet( extent::kExtentClassKinds, s.kind ) || s.scope.empty() )
        {
            continue;
        }
        if( !isDefinitionNotDeclaration( s ) )
        {
            key.assign( s.scope ).append( "::" ).append( s.name );
            ids.declared.try_emplace( key, '\0' );
        }
        if( ids.classesByName.find( s.scope ) != ids.classesByName.end() )
        {
            continue;
        }
        buildShadowKey( key, s.fileId, s.scope );
        if( ids.fileNamespaces.try_emplace( key, '\0' ).second && s.fileId < ids.namespacesOfFile.size() )
        {
            ids.namespacesOfFile[ s.fileId ].push_back( s.scope );
        }
    }
}

// per file, the C-family symbols in (start, end descending, id) order — the order a containment sweep needs
inline SymbolsByFile cFamilySymbolsBySpan( const IngestResult& ing )
{
    SymbolsByFile perFile = symbolsByFileInIdOrder( ing, []( const Symbol& s ) { return extent::inSet( extent::kHeadRuleLangs, s.lang ); } );
    const auto spanOrder = [ & ]( NodeId a, NodeId b )
    {
        const Symbol& x = ing.symbols[ a ];
        const Symbol& y = ing.symbols[ b ];
        if( x.sigStartByte != y.sigStartByte ) { return x.sigStartByte < y.sigStartByte; }
        if( x.endByte != y.endByte )           { return x.endByte > y.endByte; }
        return a < b;
    };
    for( FileSymbols& list : perFile )
    {
        std::sort( list.begin(), list.end(), spanOrder );
    }
    return perFile;
}

// one file's containment sweep with a stack of open classes: every class gets its innermost enclosing class, every member
// the innermost enclosing class of its scope's name
inline void sweepFileNesting( const IngestResult& ing, const FileSymbols& list, ClassIdentity& ids )
{
    std::vector<NodeId> open;
    for( NodeId id : list )
    {
        const Symbol& s = ing.symbols[ id ];
        while( !open.empty() && ing.symbols[ open.back() ].endByte < s.endByte )
        {
            open.pop_back();   // the innermost open class ends before this symbol does: it cannot contain it
        }
        if( extent::inSet( extent::kExtentClassKinds, s.kind ) )
        {
            ids.enclosingClass[ id ] = open.empty() ? kNoNode : open.back();
            open.push_back( id );
        }
        else if( !s.scope.empty() )
        {
            const auto owner = std::find_if( open.rbegin(), open.rend(), [ & ]( NodeId c ) { return ing.symbols[ c ].name == s.scope; } );
            ids.ownerClass[ id ] = ( owner == open.rend() ) ? kNoNode : *owner;
        }
    }
}

// "<classId>#<member name>" for every bodiless member inside that class's span
inline HashMap<std::string, char> bodilessMembersByClass( const IngestResult& ing, const ClassIdentity& ids )
{
    HashMap<std::string, char> declaresMember;
    std::string                key;
    for( const Symbol& s : ing.symbols )
    {
        if( extent::inSet( extent::kHeadRuleLangs, s.lang ) && !extent::inSet( extent::kExtentClassKinds, s.kind ) && ids.ownerClass[ s.id ] != kNoNode && !isDefinitionNotDeclaration( s ) )
        {
            buildShadowKey( key, ids.ownerClass[ s.id ], s.name );
            declaresMember.try_emplace( key, '\0' );
        }
    }
    return declaresMember;
}

// one out-of-line member among the classes of its scope's name: the one in its file when there is one; among several there,
// the nearest PRECEDING one whose body DECLARES it (C++ defines a member out of line only after the class that declares it:
// `ListRep::Iterator` defines `key` inline, so the out-of-line `key` after `Skip::Iterator` is Skip's); still ambiguous when
// none decides
inline void assignOutOfLineOwner( const IngestResult& ing, const Symbol& s, const rw::SmallVec<NodeId, 2>& candidates,
                                  const HashMap<std::string, char>& declaresMember, ClassIdentity& ids )
{
    std::string   key;
    std::uint32_t sameFile = 0;
    NodeId        declarer = kNoNode;
    for( NodeId c : candidates )
    {
        const Symbol& cls = ing.symbols[ c ];
        if( cls.fileId != s.fileId )
        {
            continue;
        }
        ids.ownerClass[ s.id ] = ( sameFile++ == 0 ) ? c : ids.ownerClass[ s.id ];
        buildShadowKey( key, c, s.name );
        const bool precedesAndDeclares = cls.sigStartByte < s.sigStartByte && declaresMember.find( key ) != declaresMember.end();
        declarer = ( precedesAndDeclares && ( declarer == kNoNode || ing.symbols[ declarer ].sigStartByte < cls.sigStartByte ) ) ? c : declarer;
    }
    if( sameFile > 1 && declarer != kNoNode )
    {
        ids.ownerClass[ s.id ] = declarer;
        sameFile               = 1;
    }
    ids.ownerAmbiguous[ s.id ] = std::uint8_t( sameFile > 1 ? 1 : 0 );
}

// an out-of-line member (`inline int Skip::Iterator::key() const { … }`) sits in no class span; unknown when its file
// defines no class of its scope's name
inline void assignOutOfLineOwners( const IngestResult& ing, ClassIdentity& ids )
{
    ids.declaredIn = bodilessMembersByClass( ing, ids );   // kept: the guarded base walk asks which CLASS declares a member (Narrower::BaseWalkGuard)
    const HashMap<std::string, char>& declaresMember = ids.declaredIn;
    for( const Symbol& s : ing.symbols )
    {
        if( !extent::inSet( extent::kHeadRuleLangs, s.lang ) || s.scope.empty() || extent::inSet( extent::kExtentClassKinds, s.kind ) || ids.ownerClass[ s.id ] != kNoNode )
        {
            continue;
        }
        if( const auto it = ids.classesByName.find( s.scope ); it != ids.classesByName.end() )
        {
            assignOutOfLineOwner( ing, s, it->second, declaresMember, ids );
        }
    }
}

// a class template's SPECIALIZATION has no class symbol (`template <typename T> class TBase<T, true>`), so its members' scope
// `TBase<T, true>` names no class and a walk reaching TBase by name never sees them — llvm's SmallVectorTemplateBase<T, true>
// defines the push_back a pointer element type instantiates. Indexed by the template's name; a primary template's own
// out-of-line members spelled `TBase<T, B>::m` land here too, which is where their bodies are
inline void addSpecializationDefinitions( const IngestResult& ing, ClassIdentity& ids )
{
    std::string key;
    for( const Symbol& s : ing.symbols )
    {
        const std::size_t open = s.scope.find( '<' );
        if( open == std::string::npos || !extent::inSet( extent::kHeadRuleLangs, s.lang ) || extent::inSet( extent::kExtentClassKinds, s.kind ) || !isDefinitionNotDeclaration( s ) )
        {
            continue;
        }
        key.assign( trimWs( std::string_view( s.scope ).substr( 0, open ) ) );
        if( ids.classesByName.find( key ) != ids.classesByName.end() )
        {
            ids.specializationDefs[ key.append( "::" ).append( s.name ) ].push_back( s.id );
        }
    }
}

inline void addNestedByName( ClassIdentity& ids )
{
    for( const auto& [ name, classIds ] : ids.classesByName )
    {
        for( NodeId c : classIds )
        {
            if( ids.enclosingClass[ c ] != kNoNode )
            {
                ids.nestedByName[ name ].push_back( c );
            }
        }
    }
    for( auto& [ name, nestedIds ] : ids.nestedByName )
    {
        std::sort( nestedIds.begin(), nestedIds.end() );   // hash-map iteration filled it: restore id order for determinism
    }
}

// an include written against an include ROOT (`"LinearMath/btVector3.h"`) resolves to no file path-precisely; as a PATH
// SUFFIX it still says which file it names — a preference between namesakes, never a narrow on its own
inline void addIncludeTargets( const IngestResult& ing, ClassIdentity& ids )
{
    ids.includeTargets.resize( ing.includes.size() );
    std::ranges::transform( ing.includes, ids.includeTargets.begin(), []( const Include& inc ) { return ClassIdentity::IncludeTarget{ inc.fileId, inc.target }; } );
    std::ranges::stable_sort( ids.includeTargets, {}, &ClassIdentity::IncludeTarget::fileId );
}

// is `baseName`, written in derived class `derived`'s base clause, a NESTED class by C++ lookup — nested in a class that
// encloses `derived`, or inherited into one? `class Iterator : public MemTableRep::Iterator` inside SkipListRep (which
// derives from MemTableRep) is; `class DBIter : public Iterator` at namespace scope is not. `derived` itself never counts:
// a class cannot be its own base, so a bare self-name must mean some other class.
inline bool isNamesakeBaseEdge( const IngestResult& ing, const ClassIdentity& ids, NodeId derived, std::string_view baseName, const ChaUpNames& chaUp,
                                NamesakeWalk& walk )
{
    const auto nested = ids.nestedByName.find( std::string( baseName ) );
    if( nested == ids.nestedByName.end() )
    {
        return false;
    }
    for( NodeId outer = ids.enclosingClass[ derived ]; outer != kNoNode; outer = ids.enclosingClass[ outer ] )
    {
        const std::string& outerName = ing.symbols[ outer ].name;
        const auto         inScope   = [ & ]( NodeId n )
        {
            const std::string& nOuter = ing.symbols[ ids.enclosingClass[ n ] ].name;
            return n != derived && ( nOuter == outerName || walk.derives( outerName, nOuter, chaUp ) );
        };
        // every candidate is asked, not up to the first yes: the candidates come in node-id (file) order, and a short circuit
        // made the RIPWIRE_STATS probes= count depend on where the matching class sat in it. The verdict is the same OR.
        const auto inScopeCount = std::ranges::count_if( nested->second, inScope );
        if( inScopeCount > 0 )
        {
            return true;
        }
    }
    return false;
}

// the inheritance graph with namesake edges removed: `realDown` by base NAME (the walk to subclasses), `realUp` by derived
// class id (the walk to ancestors)
inline void addRealInheritance( const IngestResult& ing, ClassIdentity& ids, const ChaUpNames& chaUp )
{
    NamesakeWalk walk;
    for( const Reference& ir : ing.references )
    {
        if( !ir.isInherit || ir.fromSymbol == kNoNode || ir.calleeName.empty() || !ir.qualifier.empty() )
        {
            continue;
        }
        const Symbol& d = ing.symbols[ ir.fromSymbol ];
        if( !extent::inSet( extent::kHeadRuleLangs, d.lang ) || !extent::inSet( extent::kExtentClassKinds, d.kind ) )
        {
            continue;
        }
        if( isNamesakeBaseEdge( ing, ids, d.id, ir.calleeName, chaUp, walk ) )
        {
            ++walk.namesake;
            continue;
        }
        rw::SmallVec<NodeId, 4>& down = ids.realDown[ ir.calleeName ];
        if( down.empty() || down.back() != d.id )
        {
            down.push_back( d.id );
        }
        std::vector<std::string_view>& up = ids.realUp[ d.id ];
        if( std::ranges::find( up, std::string_view( ir.calleeName ) ) == up.end() )
        {
            up.push_back( ir.calleeName );
        }
    }
    if( memstats::enabled() )
    {
        rw::emitTo( stderr, "[mem] cha_walk probes={} walks={} pushes={} namesake={}\n", walk.probes, walk.walks, walk.pushes, walk.namesake );
    }
}

// Rule 2's flat table (typed LOCALS) keeps only the final segment; the qualifier its records wrote is kept here, keyed like
// it, so class identity reads `Skip::Iterator it;` the way the lexical table reads a parameter. Two records of one variable
// writing different qualifiers are conflicting: identity then stays out and Rule 2 answers as before.
inline void addFlatQualifiers( const IngestResult& ing, ClassIdentity& ids )
{
    std::string key;
    for( const Binding& b : ing.bindings )
    {
        if( b.kind != LocalBindKind::Type || b.fromSymbol == kNoNode || b.var.empty() || b.typeName.empty() || !extent::inSet( extent::kHeadRuleLangs, ing.symbols[ b.fromSymbol ].lang ) )
        {
            continue;
        }
        buildShadowKey( key, b.fromSymbol, b.var );
        const auto [ it, inserted ] = ids.flatQualifier.try_emplace( key, ClassIdentity::FlatQualifier{ b.importedName, false } );
        if( !inserted && it->second.text != b.importedName )
        {
            it->second.conflicting = true;
        }
    }
}

inline ClassIdentity buildClassIdentity( const IngestResult& ing, const ChaUpNames& chaUp )
{
    PROFILE_SCOPE_DESCRIBE( "buildGraph/2k: Rule-2 class identity" );
    ClassIdentity ids;
    ids.symbols = &ing.symbols;
    ids.files   = &ing.files;
    addClassDefinitions( ing, ids );
    if( ids.classesByName.empty() )
    {
        return ids;   // no C-family class: Rule 2 reads nothing from the index and answers exactly as before
    }
    ids.enclosingClass.assign( ing.symbols.size(), kNoNode );
    ids.namespacesOfFile.assign( ing.files.size(), {} );
    ids.ownerClass.assign( ing.symbols.size(), kNoNode );
    ids.ownerAmbiguous.assign( ing.symbols.size(), std::uint8_t( 0 ) );
    addDeclarationsAndNamespaces( ing, ids );
    for( const FileSymbols& list : cFamilySymbolsBySpan( ing ) )
    {
        sweepFileNesting( ing, list, ids );
    }
    assignOutOfLineOwners( ing, ids );
    addSpecializationDefinitions( ing, ids );
    addNestedByName( ids );
    addIncludeTargets( ing, ids );
    addRealInheritance( ing, ids, chaUp );
    addFlatQualifiers( ing, ids );
    return ids;
}

// the receiver's WRITTEN type as Rule 2 recorded it: the final class-name segment it matches, and the declaration's
// qualifier text ("" when written bare)
struct WrittenType
{
    std::string_view name;
    std::string_view qualifier;
};

// RESOLVE-SHARED-MEMOS (r1204 finding M-1; test/resolveworkercheck.sh arm (K)). A whole-table memo that is a pure function
// of tables every resolve worker shares was a member of each worker's own objects: built once PER WORKER, its bytes and
// its build paid as many times as the pool is wide. Such a memo now lives in ONE object buildGraph owns and every worker's
// shell points at. It stays lazy (a corpus that never asks never pays): the first worker to ask builds it inside a
// std::call_once, the others wait for that build and then read tables nobody writes again. The answer cannot depend on
// which worker built it — the build reads only tables that were final before the pool started — and `builds` is the
// counter `[mem] memo_builds` reports (written inside the once, read after the workers have joined).
struct BuiltOnce
{
    std::once_flag    once;
    std::atomic<bool> done { false };   // the hot path's test: one load, no lock, once the build is in
    std::size_t       builds = 0;
    template<typename Build>
    void ensure( Build&& build )
    {
        if( !done.load( std::memory_order_acquire ) )
        {
            std::call_once( once, [ & ]
            {
                build();
                ++builds;
                done.store( true, std::memory_order_release );
            } );
        }
    }
};

// CANON-SPLIT's tables (IdentityNarrower::CanonSplit below states the rule): one definitions table's keys split at their
// LAST "::" into (scope, name) ids, and per symbol the scope id of its key text. Shared by every Narrower over that table.
// The three maps are written by the one build and read-only after it. The two per-symbol columns fill on first ask, from
// any worker: each cell is an atomic written with the SAME value whoever writes it (a pure function of the symbol and of
// the maps), so a cell two workers race to fill holds one answer either way — no lock, and nothing a schedule can change.
struct CanonSplitIndex
{
    static constexpr std::uint32_t kUnread = 0xFFFFFFFFu, kNone = 0xFFFFFFFEu;
    HashMap<std::string_view, std::uint32_t>               scopeIds;   // a key's text before its last "::" -> id
    HashMap<std::string_view, std::uint32_t>               nameIds;    // a key's text after it -> id
    HashMap<std::uint64_t, const rw::SmallVec<NodeId, 2>*> byIds;      // packPair( scope id, name id ) -> the table's entry
    std::vector<std::atomic<std::uint32_t>>                ownScope;     // per symbol: the scope id of its name (kUnread / kNone)
    std::vector<std::atomic<std::uint32_t>>                nestedScope;  // per symbol: the scope id of "scope::name"
    BuiltOnce                                              built;

    void ensureBuilt( const HashMap<std::string, rw::SmallVec<NodeId, 2>>& table, std::size_t symbolCount )
    {
        built.ensure( [ & ] { build( table, symbolCount ); } );
    }

private:
    void build( const HashMap<std::string, rw::SmallVec<NodeId, 2>>& table, std::size_t symbolCount )
    {
        ownScope    = std::vector<std::atomic<std::uint32_t>>( symbolCount );
        nestedScope = std::vector<std::atomic<std::uint32_t>>( symbolCount );
        for( std::size_t s = 0; s < symbolCount; ++s )
        {
            ownScope[ s ].store( kUnread, std::memory_order_relaxed );
            nestedScope[ s ].store( kUnread, std::memory_order_relaxed );
        }
        byIds.reserve( table.size() );
        for( const auto& [ key, defs ] : table )
        {
            const std::size_t sep = key.rfind( "::" );
            if( sep == std::string::npos )
            {
                continue;   // no "::": no "Class::callee" lookup can name it
            }
            const std::string_view whole( key );
            const std::uint32_t scope = scopeIds.try_emplace( whole.substr( 0, sep ), std::uint32_t( scopeIds.size() ) ).first->second;
            const std::uint32_t name  = nameIds.try_emplace( whole.substr( sep + 2 ), std::uint32_t( nameIds.size() ) ).first->second;
            byIds.emplace( hashutil::packPair( scope, name ), &defs );   // a key splits one way: one entry per pair
        }
    }
};

// Rule 2 through class identity — the narrowing half, owned by the Narrower and called from rule2RecvVarType. References
// buildGraph's tables plus reused scratch; one instance drives the single-threaded resolve loop.
//   (1) keep the final-segment hits whose owning class the written type NAMES (C++ lookup outward from the caller; a
//       qualifier naming the enclosing class) — every one kept returns `own` itself, byte-identical;
//   (2) with none left and one claimable class, the shallowest REAL ancestor level that defines the callee;
//   (3) with no body along the ancestry but a DECLARATION on it, the callee's definitions in the class's real subclasses:
//       the dispatch split a virtual call through an interface is.
// Steps 2-3 are CLAIMS, marked for claimFor so the ladder keeps them whole. Namesakes are told apart by evidence: a class
// visible from the file (the same file, a path-resolved include, a direct include read as a path suffix), else a shared
// namespace. EXPLAIN OR KEEP: identity replaces `own` only with an answer it can explain; a nested class visible through the
// caller's includes is never dropped (a type ALIAS the index does not see may name it: `using NodeSet =
// MachineGadgetGraph::NodeSet;`, measured on llvm); several claimable namesakes, or two same-named classes defining the
// callee at one ancestor level, leave `own` standing.
struct IdentityNarrower
{
    const HashMap<std::string, rw::SmallVec<NodeId, 2>>& canonByName;
    const rw::FileSetStore&                              fileIncludes;
    const std::vector<std::uint32_t>&                    symFileId;

    mutable std::string                                   keyText;         // memberKey's buffer
    mutable rw::SmallVec<NodeId, 2>                       nameableHits;    // keepNameableHits' subset of `own`, copied out by the caller at once
    mutable std::vector<NodeId>                           nameable;        // nameableClasses' answer, ascending
    mutable std::vector<NodeId>                           plausible;       // plausibleClasses' answer
    // a generation-stamped set over the symbol ids: next() empties it in O(1) (the stamp vector is sized once, never cleared)
    struct StampSet
    {
        std::vector<std::uint32_t> stamp;
        std::uint32_t              generation = 0;
        void next( std::size_t ids )
        {
            if( stamp.size() != ids || generation == 0xFFFFFFFFu )
            {
                stamp.assign( ids, 0u );
                generation = 0;
            }
            ++generation;
        }
        bool insert( NodeId id ) noexcept   // true when `id` was not in the set
        {
            const bool fresh = stamp[ id ] != generation;
            stamp[ id ]      = generation;
            return fresh;
        }
    };
    // steps (2)-(3) walk classes level by level. The walk's state travels as one value, handed to each step explicitly; the
    // instance below is reused scratch (the resolve loop runs it for every claim). One visited set over the symbol ids holds
    // the classes queued AND the definitions answered, so a definition reached through two same-named classes answers once.
    struct ClassLevelWalk
    {
        std::vector<NodeId>     level;   // the classes being visited
        std::vector<NodeId>     next;    // the level they queue
        StampSet                seen;
        rw::SmallVec<NodeId, 2> hits;    // the definitions answered, each once

        void start( NodeId from, std::size_t symbolCount )
        {
            seen.next( symbolCount );
            level.assign( 1, from );
            hits.clear();
        }
        void markVisited( NodeId id ) noexcept   // `id` counts as reached (the ancestor walk never re-enters its receiver)
        {
            seen.insert( id );
        }
        bool queueNext( NodeId cls )   // true when `cls` was not reached before (it is then on the next level)
        {
            if( !seen.insert( cls ) )
            {
                return false;
            }
            next.push_back( cls );
            return true;
        }
        void addHit( NodeId def )
        {
            if( seen.insert( def ) ) { hits.push_back( def ); }
        }
        // visitLevel( level ) for each level in turn, at most maxDepth of them, each queueing the next; the walk stops early
        // when visitLevel returns true, and says whether it did
        bool forEachLevel( int maxDepth, const auto& visitLevel )
        {
            for( int depth = 0; depth < maxDepth && !level.empty(); ++depth )
            {
                next.clear();
                if( visitLevel( std::span<const NodeId>( level ), depth ) )
                {
                    return true;
                }
                level.swap( next );
            }
            return false;
        }
    };
    mutable ClassLevelWalk                                classWalk;
    mutable HashMap<std::string, rw::SmallVec<NodeId, 2>> subclassMemo;    // step 3 per (receiver class, callee)
    mutable const Reference*                              claimRef       = nullptr;
    mutable bool                                          subclassClaim  = false;   // lane L6: claimRef's claim is step (3), the dispatch split
    mutable bool                                          lookupLexical  = false;   // nameable came from an enclosing class or a class qualifier
    // NARROW-MEMO: two pure functions the class walk asks again for every same-named class (envoy holds hundreds of
    // `Impl` and `Config`), memoised for the loop. Neither memo reaches output: each returns what the walk computes.
    //   ancestorMemo: a class NAME -> every name derivesFromName reaches from it (chaUp is fixed for the loop; keyed
    //                 to the one table it was built from), so `nestedInAncestorOf` is one set probe per candidate
    //   visibleMemo:  (fromFile, defFile) -> fileVisibleFrom's include-target suffix answer
    mutable HashMap<std::string, ankerl::unordered_dense::set<std::string_view>> ancestorMemo;
    mutable const ChaUpNames*                             ancestorMemoOf = nullptr;
    mutable HashMap<std::uint64_t, bool>                  visibleMemo;
    //   plausibleMemo: (a name's class list, a file) -> plausibleClasses' answer (lane PF2, PLAUSIBLE-MEMO). That answer reads
    //                 every class of the name (a visibility test per class), and class identity asked it again and again for
    //                 facts no callee changes: ownedBy's out-of-line branch (43.6M asks over 14.0M distinct (definition, class)
    //                 pairs on llvm-project/clang), the ancestor and subclass walks' base levels (the whole of a cold
    //                 llvm-project profile once the guarded walk was kept). It depends only on the list and the file, so it is
    //                 kept per (file, the list's first class — a class is in one name's list only); the list's address is kept
    //                 with it and a different list recomputes. `all`: every class of the name (no copy kept).
    struct PlausibleAnswer
    {
        const rw::SmallVec<NodeId, 2>* named = nullptr;
        bool                           all   = false;
        std::vector<NodeId>            some;   // ascending, as the list is
    };
    mutable HashMap<std::uint64_t, PlausibleAnswer>       plausibleMemo;
    mutable std::size_t                                   ownedAsks = 0, plausibleReads = 0;   // RIPWIRE_STATS `[mem] plausible`: ownedBy's out-of-line asks; plausibleOfName answers read

    IdentityNarrower( const HashMap<std::string, rw::SmallVec<NodeId, 2>>& canon, const rw::FileSetStore& incl,
                      const std::vector<std::uint32_t>& symFile ) noexcept
        : canonByName( canon ), fileIncludes( incl ), symFileId( symFile ) {}

    bool claimFor( const Reference& r ) const noexcept
    {
        return claimRef == &r;
    }

    // lane L6: is THIS reference's claim the dispatch split — step (3), the callee's definitions in the receiver class's real
    // subclasses, the class declaring it with no body along its ancestry — which graph.h's dispatch tier decides
    bool dispatchClaimFor( const Reference& r ) const noexcept
    {
        return claimRef == &r && subclassClaim;
    }

    bool forgetClaim() const noexcept
    {
        claimRef      = nullptr;
        subclassClaim = false;
        return false;
    }

    const rw::SmallVec<NodeId, 2>* narrow( const Reference& r, WrittenType type, const rw::SmallVec<NodeId, 2>* own, const ClassIdentity& ids,
                                           const ChaUpNames& chaUp ) const
    {
        claimRef      = nullptr;
        subclassClaim = false;
        nameableClasses( type, r, ids, chaUp, /*verifiedNamespace=*/ false );
        if( own != nullptr )
        {
            if( const rw::SmallVec<NodeId, 2>* const kept = keepNameableHits( r, *own, ids ); kept != nullptr )
            {
                return kept;
            }
        }
        return claimFromAncestry( r, type, own, ids, chaUp );
    }

    // step (1): `own` itself when every hit's owner is nameable — or when a nested namesake is in the caller's sight, which
    // a type alias may name — the nameable subset otherwise, nullptr when none is
    const rw::SmallVec<NodeId, 2>* keepNameableHits( const Reference& r, const rw::SmallVec<NodeId, 2>& own, const ClassIdentity& ids ) const
    {
        const std::uint32_t callerFile = symFileId[ r.fromSymbol ];
        if( !lookupLexical && std::ranges::any_of( own, [ & ]( NodeId h ) { return nestedNamesakeInSight( h, callerFile, ids ); } ) )
        {
            return &own;
        }
        nameableHits.clear();
        for( NodeId h : own )
        {
            if( memberNameable( h, ids ) ) { nameableHits.push_back( h ); }
        }
        if( nameableHits.size() == own.size() )
        {
            return &own;
        }
        return nameableHits.empty() ? nullptr : &nameableHits;
    }

    // steps (2)-(3), from the one class a claim can stand on; `own` when there is none or the ancestry explains nothing
    const rw::SmallVec<NodeId, 2>* claimFromAncestry( const Reference& r, WrittenType type, const rw::SmallVec<NodeId, 2>* own,
                                                      const ClassIdentity& ids, const ChaUpNames& chaUp ) const
    {
        if( !type.qualifier.empty() )
        {
            nameableClasses( type, r, ids, chaUp, /*verifiedNamespace=*/ true );   // a claim needs evidence
        }
        const NodeId receiverClass = claimableClass( type.name, r, ids );
        if( receiverClass == kNoNode )
        {
            return own;
        }
        bool declaredAlong = false;
        bool ambiguous     = false;
        if( const rw::SmallVec<NodeId, 2>* const inherited = inheritedDefinitions( r, receiverClass, ids, declaredAlong, ambiguous ) )
        {
            claimRef = &r;
            return inherited;
        }
        if( ambiguous || !declaredAlong )
        {
            return own;
        }
        if( const rw::SmallVec<NodeId, 2>* const split = subclassDefinitions( r, receiverClass, ids ) )
        {
            claimRef      = &r;
            subclassClaim = true;
            return split;
        }
        return own;
    }

    // the one class a claim stands on: the single plausible nameable class, unless another class of that name is in the
    // caller's sight and this one shows no sign of being meant; kNoNode otherwise
    NodeId claimableClass( std::string_view typeName, const Reference& r, const ClassIdentity& ids ) const
    {
        const std::uint32_t callerFile = symFileId[ r.fromSymbol ];
        plausibleClasses( nameable, callerFile, ids );
        const auto sameName = ids.classesByName.find( std::string( typeName ) );
        if( plausible.size() != 1 || sameName == ids.classesByName.end() )
        {
            return kNoNode;
        }
        const NodeId claimed         = plausible.front();
        const bool   namesakeInSight = std::ranges::any_of( sameName->second, [ & ]( NodeId c )
        {
            return c != claimed && fileVisibleFrom( callerFile, fileOf( c, ids ), ids );
        } );
        return ( lookupLexical || !namesakeInSight || classEvidenced( claimed, callerFile, ids ) ) ? claimed : kNoNode;
    }

    static std::uint32_t fileOf( NodeId symbol, const ClassIdentity& ids ) noexcept
    {
        return ( *ids.symbols )[ symbol ].fileId;
    }

    static std::string_view outerNameOf( NodeId cls, const ClassIdentity& ids ) noexcept
    {
        const NodeId outer = ids.enclosingClass[ cls ];
        return ( outer == kNoNode ) ? std::string_view{} : std::string_view( ( *ids.symbols )[ outer ].name );
    }

    // the caller's own class: itself when it is a class, its owner otherwise (kNoNode when unknown or ambiguous)
    static NodeId callerClassOf( NodeId from, const ClassIdentity& ids ) noexcept
    {
        if( extent::inSet( extent::kExtentClassKinds, ( *ids.symbols )[ from ].kind ) )
        {
            return from;
        }
        return ( ids.ownerAmbiguous[ from ] != 0 ) ? kNoNode : ids.ownerClass[ from ];
    }

    // is `cls` nested directly in a class whose name `ancestors` (ancestorNamesOf) holds — derivesFromName( className, its outer )
    static bool nestedInAncestorOf( NodeId cls, const ankerl::unordered_dense::set<std::string_view>& ancestors, const ClassIdentity& ids )
    {
        const std::string_view outer = outerNameOf( cls, ids );
        return !outer.empty() && ancestors.contains( outer );
    }

    // every name derivesFromName( className, name, chaUp ) is true for, memoised per class name for the loop
    const ankerl::unordered_dense::set<std::string_view>& ancestorNamesOf( std::string_view className, const ChaUpNames& chaUp ) const
    {
        if( ancestorMemoOf != &chaUp )
        {
            ancestorMemo.clear();
            ancestorMemoOf = &chaUp;
        }
        const auto [ at, inserted ] = ancestorMemo.try_emplace( std::string( className ) );
        if( inserted )
        {
            collectAncestorNames( className, chaUp, at->second );
        }
        return at->second;
    }

    // the names up to 12 chaUp steps above className, into `ancestors`. A breadth-first walk keeps each name once at its
    // shortest distance, so it reaches exactly the names the bounded walk of derivesFromName reaches.
    static void collectAncestorNames( std::string_view className, const ChaUpNames& chaUp, ankerl::unordered_dense::set<std::string_view>& ancestors )
    {
        std::vector<std::string_view> frontier{ className };
        std::vector<std::string_view> next;
        for( int depth = 0; depth < 12 && !frontier.empty(); ++depth )
        {
            next.clear();
            for( std::string_view name : frontier )
            {
                const auto up = chaUp.find( std::string( name ) );
                for( const std::string& base : ( up == chaUp.end() ? std::span<const std::string>{} : std::span<const std::string>( up->second ) ) )
                {
                    if( ancestors.insert( base ).second )
                    {
                        next.push_back( base );
                    }
                }
            }
            frontier.swap( next );
        }
    }

    bool collectIf( const rw::SmallVec<NodeId, 2>& named, const auto& pick ) const
    {
        for( NodeId c : named )
        {
            if( pick( c ) ) { nameable.push_back( c ); }
        }
        return !nameable.empty();
    }

    // the classes the written type NAMES at this call, into nameable in id order: through a qualifier; bare, outward from the
    // caller's class — a class nested directly in an enclosing class wins, then one nested in that class's ancestors — then
    // from an unknown caller's written scope; past all of those the namespace-level classes of that name. `verifiedNamespace`
    // separates an EXCLUSION from a CLAIM: to drop a hit, a namespace qualifier names every namespace-level class of its name
    // (none is provably excluded); to claim, only those whose file shows it defines something in that namespace.
    void nameableClasses( WrittenType type, const Reference& r, const ClassIdentity& ids, const ChaUpNames& chaUp, bool verifiedNamespace ) const
    {
        nameable.clear();
        lookupLexical    = false;
        const auto named = ids.classesByName.find( std::string( type.name ) );
        if( named == ids.classesByName.end() )
        {
            return;
        }
        if( !type.qualifier.empty() )
        {
            nameableThroughQualifier( named->second, type.qualifier, ids, verifiedNamespace );
            return;
        }
        if( nameableFromCallerClass( named->second, r, ids, chaUp ) )
        {
            lookupLexical = true;
            return;
        }
        if( !nameableFromCallerScope( named->second, type.name, r, ids, chaUp ) )
        {
            collectIf( named->second, [ & ]( NodeId c ) { return ids.enclosingClass[ c ] == kNoNode; } );
        }
    }

    void nameableThroughQualifier( const rw::SmallVec<NodeId, 2>& named, std::string_view qualifier, const ClassIdentity& ids, bool verifiedNamespace ) const
    {
        const std::string_view q = qualifierOuterName( qualifier );
        if( ids.classesByName.find( std::string( q ) ) != ids.classesByName.end() )
        {
            lookupLexical = collectIf( named, [ & ]( NodeId c ) { return outerNameOf( c, ids ) == q; } );
            return;
        }
        // `ns::T` names a namespace-level T; claimed only from a file showing it defines things in `ns` — an
        // `ankerl::unordered_dense::map` must not become amc's `map` (measured on a private corpus)
        std::string nsKey;
        collectIf( named, [ & ]( NodeId c ) { return ids.enclosingClass[ c ] == kNoNode && ( !verifiedNamespace || namespaceLevelIn( c, q, ids, nsKey ) ); } );
    }

    // a namespace-level class whose FILE shows it defines things in namespace `ns` (ClassIdentity::fileNamespaces): the evidence
    // a claim through a namespace qualifier stands on. `key` is the caller's scratch.
    static bool namespaceLevelIn( NodeId c, std::string_view ns, const ClassIdentity& ids, std::string& key )
    {
        buildShadowKey( key, fileOf( c, ids ), ns );
        return ids.enclosingClass[ c ] == kNoNode && ids.fileNamespaces.find( key ) != ids.fileNamespaces.end();
    }

    bool nameableFromCallerClass( const rw::SmallVec<NodeId, 2>& named, const Reference& r, const ClassIdentity& ids, const ChaUpNames& chaUp ) const
    {
        for( NodeId sc = callerClassOf( r.fromSymbol, ids ); sc != kNoNode; sc = ids.enclosingClass[ sc ] )
        {
            const std::string& scName = ( *ids.symbols )[ sc ].name;
            if( collectIf( named, [ & ]( NodeId c ) { return ids.enclosingClass[ c ] == sc; } )
             || collectIf( named, [ &, &ancestors = ancestorNamesOf( scName, chaUp ) ]( NodeId c ) { return nestedInAncestorOf( c, ancestors, ids ); } ) )
            {
                return true;
            }
        }
        return false;
    }

    // an out-of-line caller of unknown class: its written scope's name is the only evidence of where it sits
    bool nameableFromCallerScope( const rw::SmallVec<NodeId, 2>& named, std::string_view typeName, const Reference& r, const ClassIdentity& ids,
                                  const ChaUpNames& chaUp ) const
    {
        const std::string& scope = ( *ids.symbols )[ r.fromSymbol ].scope;
        if( callerClassOf( r.fromSymbol, ids ) != kNoNode || scope.empty() || ids.classesByName.find( scope ) == ids.classesByName.end() )
        {
            return false;
        }
        if( scope == typeName )
        {
            return collectIf( named, []( NodeId ) { return true; } );   // a member of a class of that very name: any of them, as before
        }
        return collectIf( named, [ & ]( NodeId c ) { return outerNameOf( c, ids ) == scope; } )
            || collectIf( named, [ &, &ancestors = ancestorNamesOf( scope, chaUp ) ]( NodeId c ) { return nestedInAncestorOf( c, ancestors, ids ); } );
    }

    // a hit owned by a NESTED class outside the nameable set whose file is visible from the caller
    bool nestedNamesakeInSight( NodeId hit, std::uint32_t callerFile, const ClassIdentity& ids ) const
    {
        const NodeId owner = ids.ownerClass[ hit ];
        return ids.ownerAmbiguous[ hit ] == 0 && owner != kNoNode && ids.enclosingClass[ owner ] != kNoNode
            && !rw::sortutil::binarySearch( nameable.begin(), nameable.end(), owner ) && fileVisibleFrom( callerFile, fileOf( owner, ids ), ids );
    }

    // a hit's owning class among the nameable ones? An unknown owner keeps the hit; an ambiguous out-of-line owner is
    // nameable when any same-file class of its scope's name is
    bool memberNameable( NodeId member, const ClassIdentity& ids ) const
    {
        const NodeId owner = ids.ownerClass[ member ];
        if( owner == kNoNode )
        {
            return true;
        }
        if( ids.ownerAmbiguous[ member ] == 0 )
        {
            return rw::sortutil::binarySearch( nameable.begin(), nameable.end(), owner );
        }
        const Symbol& m      = ( *ids.symbols )[ member ];
        const auto    scoped = ids.classesByName.find( m.scope );
        return scoped != ids.classesByName.end() && std::ranges::any_of( scoped->second, [ & ]( NodeId c )
        {
            return fileOf( c, ids ) == m.fileId && rw::sortutil::binarySearch( nameable.begin(), nameable.end(), c );
        } );
    }

    // is `defFile` visible from `fromFile` — the same file, one it path-resolvably includes, or one a DIRECT include of it
    // names as a path suffix (an include-root spelling, `"clang/Interpreter/Value.h"`; a suffix, not a basename: three
    // `Value.h` headers hold three `Value` classes in llvm)?
    bool fileVisibleFrom( std::uint32_t fromFile, std::uint32_t defFile, const ClassIdentity& ids ) const
    {
        if( fromFile == defFile || ( fileIncludes.contains( fromFile, defFile ) ) )
        {
            return true;
        }
        if( ids.files == nullptr || defFile >= ids.files->size() )
        {
            return false;
        }
        const auto [ memo, inserted ] = visibleMemo.try_emplace( hashutil::packPair( fromFile, defFile ), false );
        if( !inserted )
        {
            return memo->second;
        }
        memo->second = includeNamesAsSuffix( { .fromFile = fromFile, .defFile = defFile }, ids );
        return memo->second;
    }

    // The includer and the file whose path it may name: two file ids, named at the call so they cannot trade places.
    struct IncludeQuery
    {
        std::uint32_t fromFile = 0;
        std::uint32_t defFile  = 0;
    };
    // a DIRECT include of `fromFile` names `defFile`'s path as a suffix (fileVisibleFrom's last test; memoised there)
    static bool includeNamesAsSuffix( IncludeQuery q, const ClassIdentity& ids )
    {
        const std::uint32_t fromFile = q.fromFile;
        const std::uint32_t defFile  = q.defFile;
        const std::string_view path             = ( *ids.files )[ defFile ];
        const auto [ firstInclude, endInclude ] = rw::sortutil::equalRange( ids.includeTargets, fromFile, {}, &ClassIdentity::IncludeTarget::fileId );
        return std::any_of( firstInclude, endInclude, [ & ]( const ClassIdentity::IncludeTarget& include )
        {
            std::string_view target = include.target;
            while( target.starts_with( "./" ) )
            {
                target.remove_prefix( 2 );
            }
            return !target.empty() && path.ends_with( target ) && ( path.size() == target.size() || path[ path.size() - target.size() - 1 ] == '/' );
        } );
    }

    static bool filesShareNamespace( std::uint32_t a, std::uint32_t b, const ClassIdentity& ids ) noexcept
    {
        if( a >= ids.namespacesOfFile.size() || b >= ids.namespacesOfFile.size() )
        {
            return false;
        }
        return std::ranges::any_of( ids.namespacesOfFile[ a ], [ & ]( std::string_view x )
        {
            return std::ranges::find( ids.namespacesOfFile[ b ], x ) != ids.namespacesOfFile[ b ].end();
        } );
    }

    // does a use in file `fromFile` have EVIDENCE it means class `cls` — visible from it, or a namespace in common?
    bool classEvidenced( NodeId cls, std::uint32_t fromFile, const ClassIdentity& ids ) const
    {
        return fileVisibleFrom( fromFile, fileOf( cls, ids ), ids ) || filesShareNamespace( fromFile, fileOf( cls, ids ), ids );
    }

    // among same-named classes, the ones a use in file `fromFile` most plausibly means: those visible from it, else those
    // sharing a namespace with it, else all — a preference that orders namesakes, never one that removes the last candidate
    void plausibleClasses( std::span<const NodeId> named, std::uint32_t fromFile, const ClassIdentity& ids ) const
    {
        plausible.clear();
        for( NodeId c : named )
        {
            if( named.size() == 1 || fileVisibleFrom( fromFile, fileOf( c, ids ), ids ) ) { plausible.push_back( c ); }
        }
        for( NodeId c : ( plausible.empty() ? named : std::span<const NodeId>{} ) )
        {
            if( filesShareNamespace( fromFile, fileOf( c, ids ), ids ) ) { plausible.push_back( c ); }
        }
        if( plausible.empty() )
        {
            plausible.assign( named.begin(), named.end() );
        }
    }

    // "Class::callee", or "Scope::Class::callee" with a scope, in the one key buffer: valid until the next memberKey
    const std::string& memberKey( std::string_view scope, std::string_view cls, std::string_view callee ) const
    {
        keyText.clear();
        if( !scope.empty() )
        {
            keyText.append( scope ).append( "::" );
        }
        keyText.append( cls ).append( "::" ).append( callee );
        return keyText;
    }

    // the definitions under `key` ("Class::callee") owned by class `cls` — or, when their owner is ambiguous or unknown,
    // plausibly it — added to the walk's hits
    // true when `cls` owns a definition under `key`, whether or not an earlier step of the walk added it already. `key` is
    // usually memberKey's buffer: it is read before anything here could build another key.
    bool appendOwnedDefinitions( const std::string& key, NodeId cls, const ClassIdentity& ids, ClassLevelWalk& walk ) const
    {
        const auto it = canonByName.find( key );   // the text lookup: visitAncestor's, and a callee CANON-SPLIT cannot key
        if( it == canonByName.end() )
        {
            return false;
        }
        return appendOwnedOf( &it->second, cls, ids, walk );
    }
    // appendOwnedDefinitions for canonByName's entry `defs` (found by its key text or by CANON-SPLIT's ids; null: no entry)
    bool appendOwnedOf( const rw::SmallVec<NodeId, 2>* defs, NodeId cls, const ClassIdentity& ids, ClassLevelWalk& walk ) const
    {
        if( defs == nullptr )
        {
            return false;
        }
        const auto named = ids.classesByName.find( ( *ids.symbols )[ cls ].name );
        bool owns = false;
        for( NodeId d : *defs )
        {
            if( !ownedBy( d, cls, named == ids.classesByName.end() ? nullptr : &named->second, ids ) )
            {
                continue;
            }
            owns = true;
            walk.addHit( d );   // a definition plausible for two same-named classes of one walk is added once
        }
        return owns;
    }

    bool ownedBy( NodeId def, NodeId cls, const rw::SmallVec<NodeId, 2>* sameNamed, const ClassIdentity& ids ) const
    {
        const NodeId owner = ids.ownerClass[ def ];
        if( owner == cls )
        {
            return true;
        }
        if( ids.ownerAmbiguous[ def ] != 0 )
        {
            return fileOf( def, ids ) == fileOf( cls, ids );   // one of several same-file classes of the name
        }
        if( owner != kNoNode || sameNamed == nullptr )
        {
            return false;
        }
        return ownedOutOfLine( def, cls, *sameNamed, ids );
    }

    // ownedBy for a definition no class span holds (defined out of line in a file with no class of its scope's name): is
    // `cls` among the classes of that name the definition's file most plausibly means? Kept per (file, name) (plausibleMemo).
    bool ownedOutOfLine( NodeId def, NodeId cls, const rw::SmallVec<NodeId, 2>& sameNamed, const ClassIdentity& ids ) const
    {
        ++ownedAsks;
        const std::span<const NodeId> plausibleHere = plausibleOfName( sameNamed, fileOf( def, ids ), ids );   // defined out of line in another file
        return rw::sortutil::binarySearch( plausibleHere.begin(), plausibleHere.end(), cls );
    }

    // plausibleClasses( named, fromFile ) for a name's class list (ClassIdentity::classesByName), kept (plausibleMemo): ascending,
    // valid until the next call
    std::span<const NodeId> plausibleOfName( const rw::SmallVec<NodeId, 2>& named, std::uint32_t fromFile, const ClassIdentity& ids ) const
    {
        if( named.size() == 0 )
        {
            return {};   // plausibleClasses of no classes is none
        }
        const auto [ memo, inserted ] = plausibleMemo.try_emplace( hashutil::packPair( fromFile, named.front() ) );
        PlausibleAnswer& answer = memo->second;
        if( inserted || answer.named != &named )
        {
            ++plausibleReads;
            plausibleClasses( std::span<const NodeId>( named.data(), named.size() ), fromFile, ids );
            answer.named = &named;
            answer.all   = plausible.size() == named.size();
            answer.some.assign( answer.all ? plausible.end() : plausible.begin(), plausible.end() );
        }
        return answer.all ? std::span<const NodeId>( named.data(), named.size() ) : std::span<const NodeId>( answer.some );
    }

    // two KNOWN, distinct owning classes that share a name among the definitions — a union of namesakes, not one type's answer
    // (an unknown owner was admitted only as plausibly the walked class, so it never counts against it)
    static bool definedBySameNamedClasses( const rw::SmallVec<NodeId, 2>& defs, const ClassIdentity& ids ) noexcept
    {
        for( std::size_t a = 0; a < defs.size(); ++a )
        {
            const NodeId oa         = ids.ownerClass[ defs[ a ] ];
            const auto   namesakeOf = [ & ]( NodeId d )
            {
                const NodeId ob = ids.ownerClass[ d ];
                return ob != kNoNode && ob != oa && ( *ids.symbols )[ oa ].name == ( *ids.symbols )[ ob ].name;
            };
            if( oa != kNoNode && std::any_of( defs.begin() + a + 1, defs.end(), namesakeOf ) )
            {
                return true;
            }
        }
        return false;
    }

    // step (2): from the receiver class up the REAL inheritance level by level; the shallowest level whose classes define the
    // callee answers (several defining classes at one level: their union, an honest split — unless two of them are
    // namesakes, then `ambiguous`). `declaredAlong` reports a bodiless declaration of the callee on any class visited.
    // INHERITED-MEMO (lane PF2, 2026-11-21): the answer — hits, the result, whether a bodiless declaration was met, and the
    // ambiguity verdict a defining level gave — depends on the receiver class and the callee NAME only (every table it reads
    // is fixed for the loop), and the walk ran again for every call: after RECV-CONE-MEMO it was 6,342 of 10,110 samples of
    // a cold llvm-project resolve loop. Kept per (class, callee). The answer: the kept definitions when a level answers
    // unambiguously (valid until the next narrow), nullptr otherwise.
    struct InheritedAnswer
    {
        rw::SmallVec<NodeId, 2> hits;
        bool                    result   = false;
        bool                    declared = false;
        bool                    ambiguous = false;
    };
    mutable HashMap<std::string, InheritedAnswer> inheritedMemo;
    mutable std::string                           inheritedKey;
    mutable std::size_t                           inheritedAsks = 0, inheritedWalks = 0;   // RIPWIRE_STATS `[mem] inherited`
    const rw::SmallVec<NodeId, 2>* inheritedDefinitions( const Reference& r, NodeId receiverClass, const ClassIdentity& ids, bool& declaredAlong,
                                                         bool& ambiguous ) const
    {
        ++inheritedAsks;
        inheritedKey.assign( std::to_string( receiverClass ) ).push_back( '#' );
        inheritedKey.append( r.calleeName );
        auto [ kept, inserted ] = inheritedMemo.try_emplace( inheritedKey );
        if( inserted )
        {
            ++inheritedWalks;
            InheritedAnswer answer;
            answer.result = walkInheritedDefinitions( r, receiverClass, ids, classWalk, answer.declared, answer.ambiguous );
            answer.hits   = classWalk.hits;
            kept          = inheritedMemo.find( inheritedKey );   // the walk inserts into no memo of this one, but re-find rather than trust it
            kept->second  = std::move( answer );
        }
        const InheritedAnswer& answer = kept->second;
        declaredAlong = answer.declared || declaredAlong;
        if( !answer.hits.empty() )
        {
            ambiguous = answer.ambiguous;   // the walk sets it only where a level's hits answer
        }
        return answer.result ? &answer.hits : nullptr;
    }
    // the walk inheritedDefinitions keeps: the answering level's definitions are left in walk.hits
    bool walkInheritedDefinitions( const Reference& r, NodeId receiverClass, const ClassIdentity& ids, ClassLevelWalk& walk, bool& declaredAlong,
                                   bool& ambiguous ) const
    {
        walk.start( receiverClass, ids.symbols->size() );
        walk.markVisited( receiverClass );
        bool answered = false;
        walk.forEachLevel( 16, [ & ]( std::span<const NodeId> level, int depth )
        {
            walk.hits.clear();
            for( NodeId c : level )
            {
                declaredAlong = visitAncestor( r, c, depth > 0, ids, walk ) || declaredAlong;
            }
            if( walk.hits.empty() )
            {
                return false;
            }
            std::sort( walk.hits.begin(), walk.hits.end() );   // each definition added once: the id order own's hits have
            ambiguous = definedBySameNamedClasses( walk.hits, ids );
            answered  = !ambiguous;
            return true;
        } );
        return answered;
    }

    // the definitions under `key` that the template's specializations hold (ClassIdentity::specializationDefs), when the
    // specialization's file sees the class's: the family split one instantiation picks from
    void appendSpecializationDefinitions( const std::string& key, NodeId cls, const ClassIdentity& ids, ClassLevelWalk& walk ) const
    {
        const auto it = ids.specializationDefs.find( key );
        if( it == ids.specializationDefs.end() )
        {
            return;
        }
        const std::uint32_t classFile = fileOf( cls, ids );
        for( NodeId d : it->second )
        {
            const std::uint32_t defFile = fileOf( d, ids );
            if( defFile == classFile || fileVisibleFrom( defFile, classFile, ids ) )
            {
                walk.addHit( d );
            }
        }
    }

    // one class of the ancestor walk: whether it DECLARES the callee; its definitions appended (not at the receiver's own
    // level, which step 1 judged); its plausible direct bases queued
    bool visitAncestor( const Reference& r, NodeId c, bool appendDefinitions, const ClassIdentity& ids, ClassLevelWalk& walk ) const
    {
        const std::string& key      = memberKey( {}, ( *ids.symbols )[ c ].name, r.calleeName );
        const bool         declares = ids.declared.find( key ) != ids.declared.end();
        if( appendDefinitions )
        {
            appendOwnedDefinitions( key, c, ids, walk );
            appendSpecializationDefinitions( key, c, ids, walk );
        }
        const auto up = ids.realUp.find( c );
        for( std::string_view base : ( up == ids.realUp.end() ) ? std::span<const std::string_view>{} : std::span<const std::string_view>( up->second ) )
        {
            const auto bases = ids.classesByName.find( std::string( base ) );
            if( bases == ids.classesByName.end() )
            {
                continue;
            }
            for( NodeId b : plausibleOfName( bases->second, fileOf( c, ids ), ids ) )
            {
                walk.queueNext( b );
            }
        }
        return declares;
    }

    // step (3): the callee's definitions in the REAL subclasses of the receiver class, transitively — every runtime target of a
    // virtual call on a type whose ancestry declares the callee but defines it nowhere. Memoised per (class, callee): the
    // kept definitions (valid until the next narrow), nullptr when there are none.
    const rw::SmallVec<NodeId, 2>* subclassDefinitions( const Reference& r, NodeId receiverClass, const ClassIdentity& ids ) const
    {
        std::string memoKey = std::to_string( receiverClass ).append( "#" ).append( r.calleeName );
        auto        kept    = subclassMemo.find( memoKey );
        if( kept == subclassMemo.end() )
        {
            ClassLevelWalk& walk = classWalk;
            walk.start( receiverClass, ids.symbols->size() );
            walk.forEachLevel( 32, [ & ]( std::span<const NodeId> level, int )
            {
                for( NodeId c : level )
                {
                    visitSubclassesOf( r, c, ids, walk );
                }
                return false;
            } );
            std::sort( walk.hits.begin(), walk.hits.end() );   // each definition added once
            kept = subclassMemo.emplace( std::move( memoKey ), walk.hits ).first;
        }
        return kept->second.empty() ? nullptr : &kept->second;
    }

    // does `d`'s base clause, read from d's own file, plausibly mean `c` among the classes of c's name (`named`)? Memoised per
    // (d, c) (SUBCLASS-CLAUSE-MEMO, lane PF2): the answer is the callee's business not at all, and step (3) asked it again
    // for every (receiver class, callee) — a visibility test per class of the name each time, the hotspot on
    // llvm-project/clang after INHERITED-LEVELS-MEMO.
    mutable HashMap<std::uint64_t, bool> clauseMeansMemo;
    mutable std::size_t                  clauseAsks = 0, clauseReads = 0, levelsQueued = 0;   // RIPWIRE_STATS `[mem] subclass_walk`
    bool clauseMeans( NodeId d, NodeId c, const rw::SmallVec<NodeId, 2>& named, const ClassIdentity& ids ) const
    {
        ++clauseAsks;
        const auto [ memo, inserted ] = clauseMeansMemo.try_emplace( hashutil::packPair( d, c ), false );
        if( inserted )
        {
            ++clauseReads;
            const std::span<const NodeId> plausibleHere = plausibleOfName( named, fileOf( d, ids ), ids );
            memo->second = rw::sortutil::binarySearch( plausibleHere.begin(), plausibleHere.end(), c );
        }
        return memo->second;
    }

    // the real subclasses of `c` whose base clause, read from their own file, plausibly means `c`: their definitions of the
    // callee added, each queued once
    void visitSubclassesOf( const Reference& r, NodeId c, const ClassIdentity& ids, ClassLevelWalk& walk ) const
    {
        const std::string& cname = ( *ids.symbols )[ c ].name;
        const auto         down  = ids.realDown.find( cname );
        const auto         named = ids.classesByName.find( cname );
        if( down == ids.realDown.end() || named == ids.classesByName.end() )
        {
            return;
        }
        for( NodeId d : down->second )
        {
            if( !clauseMeans( d, c, named->second, ids ) || !walk.queueNext( d ) )
            {
                continue;   // d derives from another class of that name, or was reached already
            }
            if( !appendClassDefinitions( r, d, ids, walk ) )
            {
                appendInheritedBody( r, d, ids, walk );
            }
        }
    }

    // `cls`'s own definitions of the callee added to the walk's hits; true when it owns one. CPP-PTR-ALIAS (C1): a nested class defined OUT OF
    // LINE (`class Mgr::RangeTimerImpl : public Timer { bool enabled() … }`) scopes its members by the written name,
    // "Mgr::RangeTimerImpl", never by the class's own name alone; ownedBy keeps that class's definitions only (an in-class
    // nested class keys by its own name, and the second key misses, harmlessly)
    bool appendClassDefinitions( const Reference& r, NodeId cls, const ClassIdentity& ids, ClassLevelWalk& walk ) const
    {
        const Symbol& c = ( *ids.symbols )[ cls ];
        ++canonSplit.asks;
        if( const std::optional<std::uint32_t> callee = canonSplitName( r.calleeName, ids ); callee.has_value() )
        {
            ++canonSplit.keyed;
            if( *callee == CanonSplit::kNone )
            {
                return false;   // no key of canonByName ends in "::callee": neither lookup below can hit
            }
            bool owns = appendOwnedOf( canonSplitEntry( canonSplitScope( cls, false, ids ), *callee ), cls, ids, walk );
            if( !c.scope.empty() )
            {
                owns = appendOwnedOf( canonSplitEntry( canonSplitScope( cls, true, ids ), *callee ), cls, ids, walk ) || owns;
            }
            return owns;
        }
        bool owns = appendOwnedDefinitions( memberKey( {}, c.name, r.calleeName ), cls, ids, walk );
        if( !c.scope.empty() )
        {
            owns = appendOwnedDefinitions( memberKey( c.scope, c.name, r.calleeName ), cls, ids, walk ) || owns;
        }
        return owns;
    }

    // CANON-SPLIT (lane PF3, 2026-11-21; test/guardedwalkcheck.sh CS). appendClassDefinitions asks canonByName for
    // "Class::callee" (and "Scope::Class::callee") once per class step (3) and the inherited-body walk visit — every real
    // subclass of the receiver class, for every (class, callee) — building each key text and hashing it into the whole
    // definitions table: on llvm-project's cold map the largest frame of the resolve loop at df8a5dfd4 (string building,
    // memmove and that table's find under appendClassDefinitions). canonByName is fixed for the loop, so its keys are split
    // once at their LAST "::" into (scope, name) ids: a callee with no ':' in it matches a key exactly when the key splits
    // into (the class's key text, the callee) — the callee holds no "::" and cannot extend one — so the lookup becomes a
    // per-symbol scope id (kept), the callee's id (kept for the last callee asked) and one integer-keyed probe. A callee with
    // a ':' (or none) keeps the text lookup.
    // The tables live in a CanonSplitIndex every Narrower over this definitions table shares (RESOLVE-SHARED-MEMOS); what is
    // left here is one caller's scratch.
    struct CanonSplit
    {
        static constexpr std::uint32_t kUnread = CanonSplitIndex::kUnread, kNone = CanonSplitIndex::kNone;
        std::string                                               lastCallee;   // the callee text the last name id was read for
        std::uint32_t                                             lastCalleeId = kNone;
        std::string                                               text;         // "scope::name" scratch
        bool                                                      lastRead = false;
        std::size_t                                               asks = 0, keyed = 0;   // RIPWIRE_STATS `[mem] canon_split`
    };
    mutable CanonSplit canonSplit;
    // the shared tables over canonByName, set by whoever builds this Narrower (buildGraph; ResolveWorker for the Java one).
    // Unset, every lookup takes the text path: the same answers, and `[mem] canon_split keyed=0` says so.
    mutable CanonSplitIndex* canonIndex = nullptr;
    // the callee's name id (kNone: no key ends in it), or nullopt when the text lookup must answer (a ':' in the callee, or none)
    std::optional<std::uint32_t> canonSplitName( std::string_view callee, const ClassIdentity& ids ) const
    {
        if( canonIndex == nullptr || callee.empty() || callee.find( ':' ) != std::string_view::npos )
        {
            return std::nullopt;
        }
        canonIndex->ensureBuilt( canonByName, ids.symbols->size() );
        if( !canonSplit.lastRead || callee != canonSplit.lastCallee )
        {
            const auto it              = canonIndex->nameIds.find( callee );
            canonSplit.lastRead        = true;
            canonSplit.lastCallee.assign( callee );
            canonSplit.lastCalleeId    = it == canonIndex->nameIds.end() ? CanonSplit::kNone : it->second;
        }
        return canonSplit.lastCalleeId;
    }
    // the scope id of class `cls`'s key text — its name, or (nested) "scope::name" — kept per symbol; kNone: no key has it
    std::uint32_t canonSplitScope( NodeId cls, bool nested, const ClassIdentity& ids ) const
    {
        // reached only after canonSplitName answered, so the index is set and built. A relaxed load and store: the cell's
        // value is the same whoever fills it (CanonSplitIndex above)
        std::atomic<std::uint32_t>& cell = ( nested ? canonIndex->nestedScope : canonIndex->ownScope )[ cls ];
        std::uint32_t               kept = cell.load( std::memory_order_relaxed );
        if( kept == CanonSplit::kUnread )
        {
            const Symbol& c = ( *ids.symbols )[ cls ];
            std::string_view text = c.name;
            if( nested )
            {
                canonSplit.text.assign( c.scope ).append( "::" ).append( c.name );
                text = canonSplit.text;
            }
            const auto it = canonIndex->scopeIds.find( text );
            kept          = it == canonIndex->scopeIds.end() ? CanonSplit::kNone : it->second;
            cell.store( kept, std::memory_order_relaxed );
        }
        return kept;
    }
    const rw::SmallVec<NodeId, 2>* canonSplitEntry( std::uint32_t scope, std::uint32_t name ) const
    {
        if( scope == CanonSplit::kNone )
        {
            return nullptr;
        }
        const auto it = canonIndex->byIds.find( hashutil::packPair( scope, name ) );
        return it == canonIndex->byIds.end() ? nullptr : it->second;
    }

    // the plausible direct bases of `c` (its base clause read from its own file) not in `visited`, appended to it and to `next`
    void queueUnvisitedBases( NodeId c, const ClassIdentity& ids, std::vector<NodeId>& visited, std::vector<NodeId>& next ) const
    {
        const auto up = ids.realUp.find( c );
        for( std::string_view base : ( up == ids.realUp.end() ) ? std::span<const std::string_view>{} : std::span<const std::string_view>( up->second ) )
        {
            const auto bases = ids.classesByName.find( std::string( base ) );
            if( bases == ids.classesByName.end() )
            {
                continue;
            }
            for( NodeId b : plausibleOfName( bases->second, fileOf( c, ids ), ids ) )
            {
                if( visitSet.insert( b ) )   // not in `visited` (stampVisited put it in the set; a push puts it here)
                {
                    visited.push_back( b );
                    next.push_back( b );
                }
            }
        }
    }

    // `visited` as a generation-stamped set over the symbol ids, for queueUnvisitedBases' membership test (lane PF2,
    // VISITED-STAMP): a linear find over a list that holds every plausible namesake of every base reached was the hottest
    // frame of llvm-project/clang's resolve loop once the levels were kept (2,551 of ~4,200 resolve samples, wmemchr)
    mutable StampSet visitSet;
    void stampVisited( const std::vector<NodeId>& visited, const ClassIdentity& ids ) const
    {
        visitSet.next( ids.symbols->size() );
        for( NodeId v : visited )
        {
            visitSet.insert( v );
        }
    }

    // CPP-PTR-ALIAS (C2): a real subclass `d` of the receiver class that defines no body of the callee runs the one it INHERITS
    // through another base — `class ConnectionSocketImpl : public SocketImpl, public virtual ConnectionSocket` runs
    // SocketImpl::isOpen on a ConnectionSocket receiver whose contract Socket declares. The shallowest ancestor level of `d`
    // whose classes own a definition answers (several at one level: their union, the split lists them all); a level of
    // declarations alone walks on. Bounded like the ancestor walk; its own visited list, so the subclass walk's state is kept.
    // INHERITED-LEVELS-MEMO (lane PF2, 2026-11-21): the levels are the callee's business only in which one answers — the
    // classes on each level are read from base clauses and files alone (queueUnvisitedBases: plausibleClasses per base name,
    // a visibility test per class of it). On llvm-project/clang the walk re-read them for every (receiver class, callee),
    // and it was the hotspot after CONE-MEMO. So each subclass's levels are kept as first reached — level k+1 queued from
    // level k with the same `visited` list, in the same order — and a later callee reads the kept levels.
    struct InheritedLevels
    {
        std::vector<NodeId>        classes;          // the levels, flattened
        std::vector<std::uint32_t> ends{ 1 };        // classes.size() after each level; level 0 is { d }
        std::vector<NodeId>        visited;          // queueUnvisitedBases' visited list after the last kept level was queued
    };
    mutable HashMap<NodeId, InheritedLevels> inheritedLevels;
    mutable std::vector<NodeId>              inheritedNext;

    // `d`'s level `depth` of the inherited-body walk (empty past the last), keeping it when no earlier walk reached it
    std::span<const NodeId> inheritedLevel( NodeId d, std::size_t depth, const ClassIdentity& ids ) const
    {
        const auto [ it, inserted ] = inheritedLevels.try_emplace( d );
        InheritedLevels& lv = it->second;
        if( inserted )
        {
            lv.classes.assign( 1, d );
            lv.visited.assign( 1, d );
        }
        while( lv.ends.size() <= depth && lv.ends.back() > ( lv.ends.size() >= 2 ? lv.ends[ lv.ends.size() - 2 ] : 0u ) )
        {
            const std::size_t from = lv.ends.size() >= 2 ? lv.ends[ lv.ends.size() - 2 ] : 0u;
            const std::size_t to   = lv.ends.back();
            ++levelsQueued;
            stampVisited( lv.visited, ids );
            inheritedNext.clear();
            for( std::size_t at = from; at < to; ++at )
            {
                queueUnvisitedBases( lv.classes[ at ], ids, lv.visited, inheritedNext );
            }
            lv.classes.insert( lv.classes.end(), inheritedNext.begin(), inheritedNext.end() );
            lv.ends.push_back( std::uint32_t( lv.classes.size() ) );
        }
        if( depth >= lv.ends.size() )
        {
            return {};
        }
        const std::size_t from = depth == 0 ? 0u : lv.ends[ depth - 1 ];
        return std::span<const NodeId>( lv.classes.data() + from, lv.ends[ depth ] - from );
    }

    void appendInheritedBody( const Reference& r, NodeId d, const ClassIdentity& ids, ClassLevelWalk& walk ) const
    {
        for( std::size_t depth = 0; depth < 16; ++depth )
        {
            const std::span<const NodeId> level = inheritedLevel( d, depth, ids );
            if( level.empty() )
            {
                return;
            }
            bool found = false;
            for( NodeId c : level )
            {
                found = ( depth > 0 && appendClassDefinitions( r, c, ids, walk ) ) || found;
            }
            if( found )
            {
                return;
            }
        }
    }
};

inline bool NamesakeWalk::derives( std::string_view outerName, std::string_view base, const ChaUpNames& chaUp )
{
    ++probes;
    const auto [ at, inserted ] = ancestorsOf.try_emplace( outerName );
    if( inserted )
    {
        IdentityNarrower::collectAncestorNames( outerName, chaUp, at->second );
        ++walks;
        pushes += at->second.size();
    }
    return at->second.contains( base );
}

// One-hop receiver narrowing over the canonical scope::name → definition-ids map (built once by buildGraph).
// Holds only const references to maps buildGraph owns — no state, no allocation, no copy of the symbol table.
struct Narrower
{
    const HashMap<std::string, rw::SmallVec<NodeId, 2>>& canonByName;   // "Scope::name" → def ids (defs only)
    // P2-D Rule 2 binding table: "<fromSymbolId>#<var>" → the variable's resolved TYPE name (a class/struct in
    // canonByName), or the empty string as a TOMBSTONE marking an AMBIGUOUS var (bound to ≥2 distinct types in
    // one scope) — looked up but never narrowed. buildGraph builds it from IngestResult::bindings. Empty when
    // there are no bindings, so Rule 2 simply never fires (degrades to the unchanged ladder).
    const HashMap<std::string, FlatRecvType>&            varType;
    // Rule 2's LEXICAL table for names with a ParamType declaration (see ScopedRecvDecl above). A name found here is
    // answered here ONLY — varType is not consulted.
    const ScopedRecvDecls&                               scopedDecls;
    // P2-D Rule 3 include table: caller fileId → every file it reaches over >= 1 include / import edge, read in ascending
    // id order (resolved file→file by basename, exactly like graph.h::resolveIncludeAdj; the caller's own file is NEVER
    // in its own set). buildGraph builds it once from IngestResult::includes. Empty when the repo has no
    // include/import edges, so Rule 3 simply never fires (degrades to the unchanged ladder). A read-only seam:
    // buildGraph owns the rw::FileSetStore (infra/fileSetStore.h), the Narrower only reads it.
    const rw::FileSetStore&                              fileIncludes;
    // CPP-EXTQUAL-VETO: the set Rule 3 ALONE reads — fileIncludes plus the C/C++ include-root edges (resolve.h
    // kCallNarrowReadsCIncludeRoots), or fileIncludes itself when the tree has none. Rule 2's class identity keeps fileIncludes.
    const rw::FileSetStore&                              rule3Includes;
    // per-symbol fileId (view into ing.symbols' fileIds), so Rule 3 can group candidate defs by their file
    // without a reference to the whole IngestResult. buildGraph owns the backing vector.
    const std::vector<std::uint32_t>&                    symFileId;
    // "Class::m" → the classes a class-scope `using Base::m;` re-exports `m` from (buildUsingReexports above). Read by
    // ownMethodSet only; empty on a corpus without one, where every probe is the plain canonByName hit it always was.
    const HashMap<std::string, std::vector<std::string>>& usingReexports;
    // RESOLVE-WORKERS: the flat table is SHARED and read-only here, but (L) call-result typing can ADD a key to it while the
    // loop runs (a C++ `auto` declaration typed by the call it is initialised from). An insert into a shared hash table is
    // not a thing N workers may do, so the worker that makes it puts the entry in its OWN overlay and hands the pointer
    // here. A key is in the base OR the overlay, never both, so this lookup order is the one-table lookup it replaced.
    // nullptr: no overlay (the build-time Narrower, and every Narrower a one-worker run makes).
    const HashMap<std::string, FlatRecvType>* const varTypeAdds;

    // the flat table's entry for `key`, the overlay included; nullptr when neither holds it
    const FlatRecvType* flatRecvTypeOf( const std::string& key ) const noexcept
    {
        if( const auto vit = varType.find( key ); vit != varType.end() )
        {
            return &vit->second;
        }
        if( varTypeAdds != nullptr )
        {
            if( const auto oit = varTypeAdds->find( key ); oit != varTypeAdds->end() )
            {
                return &oit->second;
            }
        }
        return nullptr;
    }

    // reused key-assembly buffers — one `Narrower` drives the whole (single-threaded) resolve loop, so the
    // `scope::name` / `<fromSymbol>#var` lookup keys are built IN PLACE (clear()+append(), capacity kept) into
    // these instead of a fresh std::string per reference. The BYTES are identical to the old `+` concats, so the
    // map lookups — and the resolved graph — are byte-for-byte unchanged; only the per-ref malloc churn is gone.
    mutable std::string keyScope;   // "Scope::name" for canonByName lookups (Rule 1 + Rule 2's type::method)
    mutable std::string keyBind;    // "<fromSymbolId>#var" for the varType binding lookup (Rule 2 + L3)
    mutable std::vector<std::string_view> fieldWalk;   // Rule 2b reused base-walk frontier (views into chaUp's stored strings)
    mutable rw::SmallVec<NodeId, 2>       walkUnion;   // Phase 5: the union of a multi-base hit level (super() only) — an honest split
    IdentityNarrower identity;   // Rule 2 through class identity: its scratch, memo and claim flag live there
    mutable rw::SmallVec<NodeId, 2>       reexportUnion;   // what a type's `using Base::m;` declarations reach when it defines no `m` itself

    // CPP-BASE-BY-NAME (edge audit 2026-11-17, class 1; test/fieldnarrowcheck.sh arms (bn1)-(bn6)). The base walk below reads
    // chaUp, which keys a class by its final-segment NAME, and canonByName, which holds DEFINITIONS only. Two C++ rules were lost
    // that way, and the answer read as resolved:
    //   * lookup STOPS at the first class that declares the name. A pure virtual (`virtual State state() const = 0;`) is a
    //     declaration with no body, so the walk passed it and took a body further up — which the declaration hides;
    //   * a base name means the class the DERIVING class's scope names. `Net::Connection : public FilterManager` names
    //     Net::FilterManager; by name the walk also entered Http::FilterManager and returned its `state` (envoy: 36 callers of
    //     Http::FilterManager::state, the sampled ones all `connection_.state()` on a Network::Connection).
    // The guard restores both for the C-family walk from facts buildGraph already holds: ClassIdentity::declaredIn (the bodiless
    // members of each class) and, for a base name two in-tree classes share, the class the DERIVING class names — read in the
    // order C++ itself decides it (meantBase): the scope the clause is written in (its qualifier's last segment, else the
    // deriving class's own enclosing scope: Symbol::scope of both classes); then how the implementors map bound the clause
    // (Graph::implementorBound: a same-file declaration or an included header proves one class and marks the others as the
    // name collision); then the one candidate the deriving class's file sees through its includes. A base the evidence gives
    // to another class is not walked and its definitions are no hit; a base name that stays two classes for one deriving
    // class cannot be bound, and a hit through it is refused (nullptr: the later tiers hedge or decline — never a resolved row).
    // Absent (nullptr: every other language, a Narrower built without one) the walk is the by-name walk it was.
    // FLOORS, stated: the walk's ROOT is still the receiver type's final segment (prov="final-segment" discloses that), so a
    // bodiless declaration in ANY class of the root's name stops the walk (a refusal, never a wrong row); a scope is compared
    // by its innermost name (`a::detail` and `b::detail` read alike: then the next evidence decides); a walk through a type
    // ALIAS or a class with no definition in the tree has no deriving class to judge by and stays by name.
    // BASE-EDGES-BY-DERIVED's CSR (baseEdgesOf below): a pure function of the guard's implementors map, so ONE copy, kept in
    // the guard every worker's Narrower points at (RESOLVE-SHARED-MEMOS), built by whichever worker asks first.
    struct BaseEdgesByDerived
    {
        std::vector<std::uint32_t>                   start;   // derived id -> its first edge in `edge`; size implementors + 1
        std::vector<std::pair<NodeId, std::uint8_t>> edge;
        BuiltOnce                                    built;
    };
    struct BaseWalkGuard
    {
        const ClassIdentity&                          ids;
        const std::vector<std::vector<NodeId>>&       implementors;   // class id → the classes deriving from it, ascending (Graph::implementors)
        const std::vector<std::vector<std::uint8_t>>& bound;          // parallel: how each edge was bound (ifacedispatch.h BaseBound)
        const HashMap<std::string, std::vector<std::string>>& chaUp;  // class name → its direct base names: the graph the cone questions walk
        HashMap<std::string, std::string_view>        baseQualifier;  // "<derived class id>#<base name>" → the qualifier its base clause wrote (views into ing.references)
        mutable BaseEdgesByDerived                    byDerived;      // the implementors map read backwards: built once, on the first ask of any worker
    };
    // the qualifier each C-family base clause wrote (`Http` for `: public Http::FilterManager`; Reference::memberRoot on an inherit
    // reference, ingest_relations.h emitBaseRef). Two clauses of one class naming one base keep the first.
    static HashMap<std::string, std::string_view> baseClauseQualifiers( const IngestResult& ing )
    {
        HashMap<std::string, std::string_view> out;
        std::string                            key;
        for( const Reference& ir : ing.references )
        {
            if( !ir.isInherit || ir.fromSymbol == kNoNode || ir.memberRoot.empty() || ir.calleeName.empty() || !extent::inSet( extent::kHeadRuleLangs, ir.lang ) )
            {
                continue;
            }
            buildShadowKey( key, ir.fromSymbol, ir.calleeName );
            out.try_emplace( key, std::string_view( ir.memberRoot ) );
        }
        return out;
    }
    static constexpr std::uint8_t kBaseBoundOther = 2;   // BaseBound::Other, which ifacedispatch.h defines after this header (graph.h asserts the value)
    mutable const BaseWalkGuard* baseGuard = nullptr;    // set by buildGraph once the implementors map is built
    // per fieldWalk entry of a guarded walk: the classes the name means there (empty: by name), and whether one deriving class
    // left two of them standing
    struct MeantClasses
    {
        rw::SmallVec<NodeId, 2> ids;
        bool                    unbound = false;
    };
    mutable std::vector<MeantClasses> walkMeant;
    mutable std::vector<NodeId>           standingBases;   // meantBase: one deriving class's bases of a name the evidence leaves standing
    mutable std::vector<NodeId>           drawnBases;      // meantBase: the classes of a name the map draws one deriving class's clause to
    mutable std::string                   guardKey;        // reused "<id>#<name>" / class-name lookup key of the guarded walk
    mutable bool                          coneUnbound = false;   // guardedConeOwns refused a candidate because a base on the way could not be bound
    mutable std::string                   coneOf;      // guardedConeOwns: the class whose guarded base closure is kept
    mutable std::vector<std::string_view> coneNames;   // its names (views into chaUp's stored strings and coneOf)
    mutable std::vector<MeantClasses>     coneMeant;
    // RIPWIRE_STATS `[mem] guarded_walk` (test/guardedwalkcheck.sh): guardedBaseWalk calls, the walks it began (roots kept,
    // plus walks over another table), the cone closures expanded (keepGuardedCone), and meantBase evaluations — deterministic
    // counts, never output
    struct GuardedWalkStats
    {
        std::size_t calls = 0, walks = 0, cones = 0, meant = 0;
        std::size_t answered = 0;   // GUARDED-ANSWER-MEMO: calls replayed from a kept answer (RIPWIRE_STATS `[mem] guarded_answer`)
    };
    mutable GuardedWalkStats guardedWalkStats;

    explicit Narrower( const HashMap<std::string, rw::SmallVec<NodeId, 2>>& canon,
                       const HashMap<std::string, FlatRecvType>&            vt,
                       const ScopedRecvDecls&                               scoped,
                       const rw::FileSetStore&                              incl,
                       const std::vector<std::uint32_t>&                    symFile,
                       const HashMap<std::string, std::vector<std::string>>& reexports,
                       const rw::FileSetStore*                              rule3Incl = nullptr,
                       const HashMap<std::string, FlatRecvType>*            varAdds   = nullptr ) noexcept
        : canonByName( canon ), varType( vt ), scopedDecls( scoped ), fileIncludes( incl ), rule3Includes( rule3Incl != nullptr ? *rule3Incl : incl ),
          symFileId( symFile ), usingReexports( reexports ), varTypeAdds( varAdds ),
          identity( canon, incl, symFile ) {}

    // append base-10 `n` to `dst` without an intermediate std::to_string allocation (matches to_string bytes).
    static void appendUint( std::string& dst, std::uint32_t n )
    {
        char  buf[10];
        char* p = buf + sizeof( buf );
        do { *--p = char( '0' + n % 10 ); n /= 10; } while( n != 0 );
        dst.append( p, std::size_t( buf + sizeof( buf ) - p ) );
    }

    // "<n>#<var>" into the caller's own reused buffer — the key EVERY per-caller / per-file variable table in
    // this resolver is spelled with (localNameSet, stdQualifiedDecls, cppStdVarDecls, the ctypes-handle gate).
    // One statement of the spelling: five call sites used to open-code these four statements, and a table
    // written with one spelling and read with another silently finds nothing.
    static const std::string& appendSymVarKey( std::string& dst, std::uint32_t n, std::string_view var )
    {
        dst.clear();
        appendUint( dst, n );
        dst.push_back( '#' );
        dst.append( var );
        return dst;
    }

    // Rule 1 — class-membership narrow. Returns the enclosing scope's same-named definition(s) when the call
    // is a *member-scope* call inside a known class/namespace; nullptr ⇒ the caller falls through to the
    // unchanged §2a ladder. Deterministic (canonical-map insertion order = symbol-id order).
    //
    // When does a call resolve to the caller's enclosing scope? Per real name-lookup semantics:
    //   * receiver is `this` (C++) / `self` (Python) — always a member call (both languages).
    //   * C++/ObjC ALSO: a BARE unqualified call `m()` inside a member function (recv==None, no `A::`
    //     qualifier) — C++ unqualified lookup searches the CLASS scope (and enclosing namespace) before
    //     the global namespace, so `m()` inside `A::run()` binds to `A::m` when `A` defines it. This is the
    //     common idiom (explicit `this->` is rare), and where the bulk of the ambiguity actually lives.
    //   * Python does NOT do this — a bare `m()` never reaches a method (you must write `self.m()`), so a
    //     bare Python call is left to §2a. Restricting the bare case to C-family is the conservative cut.
    // In every case the narrow only fires when `callerScope::calleeName` is a real DEFINITION in canonByName,
    // so it can never invent a target the bare ladder couldn't reach — it only PICKS the right one earlier.
    const rw::SmallVec<NodeId, 2>* rule1ClassMember( const Reference& r, const std::string& callerScope ) const
    {
        if( callerScope.empty() )
        {
            return nullptr; // caller's enclosing class/namespace unknown → no narrow
        }
        if( !r.qualifier.empty() )
        {
            return nullptr; // an explicit `A::m()` is handled by E#4 canonical resolve, not here
        }

        const bool isThisSelf = ( r.recv == RecvKind::ThisObj );
        // Ruby rides the bare arm too: a receiver-less `m(args)` inside a method is an implicit-self send —
        // the language has no other reading of it — and so is a bare `m` with neither receiver nor parens
        // wherever Ruby's lexical rule says it is no local (ingest_binds.h captureRubyBareCalls, parser
        // version 130). test/rubyscopecheck.sh, Rule 1 arms; test/rubybarecallcheck.sh.
        const bool isCish      = ( r.lang == Lang::Cpp || r.lang == Lang::ObjC || r.lang == Lang::Ruby );
        const bool bareCish    = isCish && ( r.recv == RecvKind::None );   // C++ unqualified member-or-namespace lookup; Ruby implicit self
        if( !isThisSelf && !bareCish )
        {
            return nullptr; // `x.m()` (NamedVar) is Rule 2 territory (deferred) → §2a
        }

        // resolve against the enclosing scope. canonByName holds DEFS only, so a hit is a real same-scope
        // definition — resolve straight to it, skipping the cross-class/cross-file ambiguity. Key built in
        // the reused buffer (identical bytes to `callerScope + "::" + r.calleeName`).
        keyScope.clear();
        keyScope.append( callerScope ).append( "::" ).append( r.calleeName );
        const auto it = canonByName.find( keyScope );
        if( it == canonByName.end() || it->second.size() == 0 )
        {
            return nullptr;
        }
        return &it->second;   // 1+ defs in the enclosing scope (overloads stay split 1/k, but only within the scope)
    }

    // Rule 2 — receiver-VARIABLE type narrow (the deferred one-hop). For a member call `x.m()` / `x->m()`
    // (recv==NamedVar, recvVar="x") inside def `from`: look up the in-scope binding `x : Foo` and resolve `m`
    // against `Foo`'s own method set (canonByName["Foo::m"]). nullptr ⇒ fall through to the unchanged §2a ladder.
    //
    // Airtight "no wrong narrow" (the contract): it narrows ONLY when ALL hold — (1) the call has a named
    // receiver variable; (2) that var has EXACTLY ONE type binding in this scope (an ambiguous var is tombstoned
    // by buildGraph → empty type → no narrow) — or, for a name with a PARAMETER-typed declaration, the declaration
    // in scope AT THE SITE has a written type (recvVarTypeName); (3) the bound type defines `m` (canonByName, DEFS only). So the
    // returned ids are always real `Foo::m` definitions the bare ladder could also reach — Rule 2 just picks the
    // type-correct one earlier. Any uncertainty (no binding, conflicting bindings, type has no such method) →
    // honest ambiguity via §2a, never a guess. Deterministic: canonByName insertion order = symbol-id order.
    const rw::SmallVec<NodeId, 2>* rule2RecvVarType( const Reference& r, const ClassIdentity& ids, const ChaUpNames& chaUp ) const
    {
        identity.forgetClaim();
        if( r.recv != RecvKind::NamedVar || r.recvVar.empty() )
        {
            return nullptr; // not a named-receiver call
        }
        if( !r.qualifier.empty() )
        {
            return nullptr; // explicit `A::m()` → E#4 canonical, not here
        }
        if( r.fromSymbol == kNoNode )
        {
            return nullptr; // file-scope call: no per-def binding scope
        }

        // the var's type at THIS site. Empty = unbound, tombstoned, or an untyped declaration in scope → no narrow.
        const RecvVarType bound = recvVarType( r );
        if( bound.name.empty() )
        {
            return nullptr;
        }
        const auto [ qualifierKnown, qualifier ] = writtenQualifier( bound, ids );

        // resolve `m` against the bound type's own methods (defs only). Reused buffer, identical bytes to
        // `bound.name + "::" + r.calleeName`.
        keyScope.clear();
        keyScope.append( bound.name ).append( "::" ).append( r.calleeName );
        const auto it = canonByName.find( keyScope );
        const rw::SmallVec<NodeId, 2>* const own = ( it == canonByName.end() || it->second.size() == 0 ) ? nullptr : &it->second;
        if( ids.classesByName.empty() || !extent::inSet( extent::kHeadRuleLangs, r.lang ) || !qualifierKnown )
        {
            return own;   // no class identity to consult: the final-segment answer — overloads split 1/k within the type
        }
        return identity.narrow( r, WrittenType{ bound.name, qualifier }, own, ids, chaUp );
    }

    // true iff THIS reference's Rule 2 answer was a class-identity CLAIM (an inherited body or an interface dispatch split)
    // that survived the caller's language/root filter — a type fact, which the ladder keeps whole instead of trimming it by
    // file locality. forgetClaim: the caller's filter emptied Rule 2's answer; false, to close `narrowed = narrowTo( … ) || …`.
    bool identityClaimFor( const Reference& r ) const noexcept
    {
        return identity.claimFor( r );
    }

    bool forgetClaim() const noexcept
    {
        return identity.forgetClaim();
    }

    // lane L6: THIS reference's Rule 2 answer is class identity's dispatch split (IdentityNarrower::dispatchClaimFor)
    bool identityDispatchClaimFor( const Reference& r ) const noexcept
    {
        return identity.dispatchClaimFor( r );
    }

    // Rule 2b's member evidence, bundled so its signatures read as its conditions: `types` = "<Class>#<field>" → the declared type
    // (graph.h buildFieldNarrowTables, from the HAS-A compose captures), `declared` = every C/C++ member "<Owner>#<field>"
    // (memberFieldNames), typed or not, and `chaUp` = class name → its direct base names, the graph both walks read. No copy.
    struct FieldRecvTables
    {
        const HashMap<std::string, FlatRecvType>&             types;
        const HashMap<std::string, char>&                     declared;
        const HashMap<std::string, std::vector<std::string>>& chaUp;
    };

    // Rule 2b — receiver-FIELD type narrow (W1-P1-12). For a member call `f.m()` / `f->m()` (recv==NamedVar,
    // recvVar="f") inside a METHOD whose enclosing class declares a FIELD named `f` with a known type
    // (the S5-E HAS-A capture): resolve `m` against that declared type's own method set, walking DIRECT-base
    // names (chaUp) level by level when the type itself does not define `m` — the bare-field member call is
    // the idiomatic C++ shape Rule 2's local-binding table can never see. nullptr ⇒ the unchanged §2a ladder.
    //
    // Airtight "no wrong narrow" (Rule 2's contract, extended): it narrows ONLY when ALL hold —
    //   (1) named-receiver call, no explicit qualifier, from a known def in a known class scope, C-family
    //       (the field table is built from C++ field captures; Python/TS field receivers are chained
    //       accesses ingest classifies RecvKind::None, so they never even reach this rule — disclosed limit);
    //   (2) NO local DECLARATION exists for (fromSymbol, recvVar) — a parameter or declared local SHADOWS a
    //       same-named field in real C++ lookup, so declaration evidence vetoes the narrow; an assignment
    //       names the field itself and does not (`localNames`' kLocalNameDeclared bit, localNameEvidence);
    //   (3) the enclosing class declares that field with EXACTLY ONE type corpus-wide — or, when the class declares
    //       no member of that name, the ONE base declaring it at the shallowest level of a bounded breadth-first
    //       walk over chaUp does (fieldEntryAt, arm w). Same-NAMED classes
    //       collapse to one scope string here (namespaces are dropped from Symbol::scope), so a same-named
    //       field bound to two DIFFERENT types is TOMBSTONED at build ("" value) and never narrows;
    //   (4) the field's type — or exactly ONE base name at the shallowest hit level of a bounded, breadth-
    //       first walk over chaUp — actually DEFINES `m` (canonByName, DEFS only). Two distinct bases
    //       defining `m` at the same level is an honest ambiguity → refuse. So the returned ids are always
    //       real `Type::m` definitions the bare ladder could also reach — Rule 2b just picks the
    //       type-correct one earlier; any uncertainty degrades to §2a and the honest amb= split.
    // Deterministic: chaUp lists are sorted+deduped, the frontier is expanded in stored order with a fixed
    // visit cap, and canonByName insertion order = symbol-id order.
    const rw::SmallVec<NodeId, 2>* rule2bFieldRecvType( const Reference& r, const std::string& callerScope, const FieldRecvTables& fields,
                                                        const HashMap<std::string, char>& localNames ) const
    {
        if( r.recv != RecvKind::NamedVar || r.recvVar.empty() || !r.qualifier.empty() || r.fromSymbol == kNoNode )
        {
            return nullptr; // not a bare named-receiver call from a known def
        }
        if( r.lang != Lang::Cpp && r.lang != Lang::ObjC )
        {
            return nullptr; // (1) the field-type table is C++-evidence only — other languages stay on their unchanged ladder
        }
        if( callerScope.empty() || fields.types.empty() )
        {
            return nullptr; // free function (no enclosing class), or a field-capture-free corpus
        }

        const FlatRecvType* field = fieldReceiverEntry( r, callerScope, fields, localNames );
        if( field == nullptr )
        {
            return nullptr;
        }

        // (4) the declared type's own method set, then its bases — shared with Rule 2c below.
        return methodOnTypeOrBases( field->type, r, fields.chaUp );
    }

    // Rule 2b's steps (2) and (3): the field entry a named receiver reads, nullptr when a local declaration shadows it, no
    // entry or a tombstone answers, or `.` reaches a std smart pointer's own member
    const FlatRecvType* fieldReceiverEntry( const Reference& r, const std::string& callerScope, const FieldRecvTables& fields,
                                            const HashMap<std::string, char>& localNames ) const
    {
        // (2) local-shadow veto: a DECLARATION of (fromSymbol, recvVar) makes the name a LOCAL; assigning it does not.
        keyBind.clear();
        appendUint( keyBind, r.fromSymbol );
        keyBind.push_back( '#' );
        keyBind.append( r.recvVar );
        if( const auto lit = localNames.find( keyBind ); lit != localNames.end() && ( lit->second & kLocalNameDeclared ) != 0 )
        {
            return nullptr;
        }

        // (3) the field entry of the enclosing class or the one base declaring it (fieldEntryAt), "" = tombstone.
        const FlatRecvType* field = fieldEntryAt( r, callerScope, fields );
        if( field == nullptr || field->type.empty() )
        {
            return nullptr;
        }
        if( field->arrowOnly && !r.viaArrow )
        {
            return nullptr; // a std smart pointer's pointee: `.` names the smart pointer's own member (arm p)
        }
        return field;
    }

    // lane L6: a Rule 2b field receiver whose declared type defines no body of the callee along its bases but declares one —
    // class identity's dispatch split over its real subclasses (IdentityNarrower step 3), which graph.h's dispatch tier
    // decides; nullptr for anything else (Rule 2b's own answer, or nothing it can claim).
    const rw::SmallVec<NodeId, 2>* rule2bDispatchSplit( const Reference& r, const std::string& callerScope, const FieldRecvTables& fields,
                                                        const HashMap<std::string, char>& localNames, const ClassIdentity& ids, const ChaUpNames& chaUp ) const
    {
        if( r.recv != RecvKind::NamedVar || r.recvVar.empty() || !r.qualifier.empty() || r.fromSymbol == kNoNode || !extent::inSet( extent::kHeadRuleLangs, r.lang )
            || callerScope.empty() || fields.types.empty() || ids.classesByName.empty() )
        {
            return nullptr;
        }
        const FlatRecvType* field = fieldReceiverEntry( r, callerScope, fields, localNames );
        if( field == nullptr || methodOnTypeOrBases( field->type, r, fields.chaUp ) != nullptr )
        {
            return nullptr;
        }
        const rw::SmallVec<NodeId, 2>* const hits = identity.narrow( r, WrittenType{ field->type, {} }, nullptr, ids, chaUp );
        return identity.dispatchClaimFor( r ) ? hits : nullptr;
    }

    // The type-side probe Rules 2b and 2c share: `type::callee` in the type's OWN method set first (ownMethodSet: its
    // definitions plus what its using-declarations re-export), then a bounded breadth-first DIRECT-base walk (frontier
    // levels over chaUp). The SHALLOWEST level with a hit decides: exactly one hitting base name → those
    // definitions; two or more at one level → nullptr (honest ambiguity, the caller's ladder stays unchanged).
    // Deterministic: chaUp lists are sorted+deduped, the frontier is expanded in stored order with a fixed visit cap,
    // and canonByName insertion order = symbol-id order.
    // One level of the base walk: probe `name::callee` for every frontier name from `lvlEnd` on. Returns the
    // single hitting definition list and whether a SECOND base hit at this level (`multi`); every hit's
    // definitions are also appended to `walkUnion`, which the caller returns when it asked for the union.
    std::pair<const rw::SmallVec<NodeId, 2>*, bool> probeWalkLevel( std::size_t lvlEnd, std::string_view callee ) const
    {
        const rw::SmallVec<NodeId, 2>* found = nullptr;
        bool                           multi = false;
        walkUnion.clear();
        for( std::size_t i = lvlEnd; i < fieldWalk.size(); ++i )
        {
            keyScope.clear();
            keyScope.append( fieldWalk[ i ] ).append( "::" ).append( callee );
            const auto it = canonByName.find( keyScope );
            if( it == canonByName.end() || it->second.size() == 0 )
            {
                continue;
            }
            multi = multi || ( found != nullptr );
            found = &it->second;
            for( NodeId c : it->second )
            {
                walkUnion.push_back( c );
            }
        }
        return { found, multi };
    }

    // TRUE when `base` is in `typeName`'s base closure over chaUp: a direct base, a base's base, and so on. The walk is
    // expandWalkLevel's, so a closure the name cap truncates answers false — the caller treats that as "not a base".
    bool inBaseClosure( std::string_view typeName, std::string_view base, const HashMap<std::string, std::vector<std::string>>& chaUp ) const
    {
        fieldWalk.clear();
        fieldWalk.push_back( typeName );
        std::size_t lvlBegin = 0;
        while( lvlBegin < fieldWalk.size() )
        {
            const std::size_t lvlEnd = fieldWalk.size();
            expandWalkLevel( lvlBegin, lvlEnd, chaUp );
            if( std::find( fieldWalk.begin() + std::ptrdiff_t( lvlEnd ), fieldWalk.end(), base ) != fieldWalk.end() )
            {
                return true;
            }
            lvlBegin = lvlEnd;
        }
        return false;
    }

    // `name::callee`'s definitions (canonByName, DEFS only), or nullptr when the scope defines none.
    const rw::SmallVec<NodeId, 2>* definitionsIn( std::string_view scope, std::string_view callee ) const
    {
        keyScope.clear();
        keyScope.append( scope ).append( "::" ).append( callee );
        const auto it = canonByName.find( keyScope );
        return ( it != canonByName.end() && it->second.size() != 0 ) ? &it->second : nullptr;
    }

    // The type's OWN method set for the callee: its own definitions — or, when it defines none, the base members a
    // class-scope `using Base::callee;` names (usingReexports). C++ lookup stops at the first class that declares the
    // name, and a using-declaration declares it in the class itself, so `using B1::m;` in `D : B1, B2` answers B1::m
    // where the base walk refuses the two-base tie, and reaches a base the walk cannot name. A re-exported base is
    // probed by name, its own definitions else its base walk, ONE level deep: that base's own using-declarations are
    // not followed. Several using-declarations for one name answer the union of what they reach (an honest split); one
    // naming nothing the index reaches (a base outside the tree, an alias the resolver cannot follow) adds nothing, and
    // the unchanged walk runs. So does one naming a class OUTSIDE the class's base closure (inBaseClosure): C++ requires a
    // base there, so `using NotABase::m;` is mid-refactor or partial input, and trusting it pinned NotABase::m alone over
    // the real bases' tie (fieldnarrowcheck (u8); a grand-base is honoured, (u9)).
    // STATED FLOOR, decided by measurement: a class that DEFINES the callee answers its own definitions alone, even
    // when it also re-exports base overloads — which C++ puts in the same overload set. The union was built and graded
    // net-WORSE (2026-09-17, --pin-census rocksdb 0e2801ac3 + llvm-project 4d5358b1d, the 17 sites it moved, blinded
    // against source: 5 better, 4 same, 8 worse). With no parameter types the ladder cannot drop a re-exported base
    // overload the class OVERRIDES (rocksdb WriteBatch::Put's WriteBatchBase overloads) or one the arguments rule out
    // by count (the arity filter drops only too-many-arguments), and a split whose base half shares the caller's file
    // is cut to that half by the ladder's same-file tier. A call that selects the re-exported overload stays on the
    // class's own — fieldnarrowcheck (u1) pins that floor.
    // Returns canonByName storage for the class's own definitions, else `reexportUnion` (sorted by id, deduped).
    const rw::SmallVec<NodeId, 2>* ownMethodSet( std::string_view typeName, const Reference& r,
                                                  const HashMap<std::string, std::vector<std::string>>& chaUp ) const
    {
        const rw::SmallVec<NodeId, 2>* own = definitionsIn( typeName, r.calleeName );
        if( own != nullptr || usingReexports.empty() || ( r.lang != Lang::Cpp && r.lang != Lang::ObjC ) )
        {
            return own;   // the facts are C-family: a same-named Python/Ruby class keeps its own walk
        }
        const auto rit = usingReexports.find( keyScope );   // definitionsIn left `typeName::callee` in keyScope
        if( rit == usingReexports.end() )
        {
            return nullptr;
        }
        reexportUnion.clear();
        for( const std::string& base : rit->second )
        {
            if( !inBaseClosure( typeName, base, chaUp ) )
            {
                continue;   // not a base of the class: ill-formed or partial input, and the walk below decides as it always did
            }
            const rw::SmallVec<NodeId, 2>* baseDefs = definitionsIn( base, r.calleeName );
            if( baseDefs == nullptr )
            {
                baseDefs = methodOnTypeOrBases( base, r, chaUp, /*skipSelf=*/ true );   // the walk alone: canonByName storage or nullptr, never a buffer
            }
            if( baseDefs != nullptr )
            {
                reexportUnion.insert( reexportUnion.end(), baseDefs->begin(), baseDefs->end() );
            }
        }
        rw::sortutil::sortUnique( reexportUnion );
        return reexportUnion.empty() ? nullptr : &reexportUnion;
    }

    // `skipSelf` (Phase 5): start at the BASES — the type's own method set is not probed. The `super()`
    // receiver needs exactly that: `super().m()` inside class C names the first `m` in C's MRO AFTER C.
    // `unionOnMulti` (Phase 5): when two or more bases at the shallowest hit level define the callee, return the
    // UNION of their definitions instead of refusing — the `super()` walk needs it: a multi-base tie is an in-repo
    // ambiguity (Python's C3 order is not modelled), NOT a sign the MRO left the tree, and the caller's veto
    // must not fire on it. The union reaches the ladder as a narrowed multi-candidate set → an honest split.
    // A class that defines no `m` answers what its `using Base::m;` names (ownMethodSet), so `using B1::m;` in
    // `D : B1, B2` settles the two-base tie a walk would refuse. Only the type itself is read that way: a base the
    // walk reaches is probed for its own definitions, and that base's using-declarations are not read.
    const rw::SmallVec<NodeId, 2>* methodOnTypeOrBases( std::string_view typeName, const Reference& r,
                                                         const HashMap<std::string, std::vector<std::string>>& chaUp,
                                                         bool skipSelf = false, bool unionOnMulti = false ) const
    {
        if( !skipSelf )
        {
            if( const rw::SmallVec<NodeId, 2>* own = ownMethodSet( typeName, r, chaUp ) )
            {
                return own;
            }
        }
        if( baseGuard != nullptr && extent::inSet( extent::kHeadRuleLangs, r.lang ) )
        {
            return guardedBaseWalk( typeName, r, chaUp, skipSelf, unionOnMulti );   // CPP-BASE-BY-NAME: see BaseWalkGuard
        }

        fieldWalk.clear();
        fieldWalk.push_back( typeName );
        std::size_t lvlBegin = 0;
        while( lvlBegin < fieldWalk.size() )
        {
            const std::size_t lvlEnd = fieldWalk.size();
            // expand this level's bases into the next level (dedup against every visited name — cycles too). A walk the cap
            // stopped still probes the names it visited: this probe's policy, unlike fieldEntryAt's.
            expandWalkLevel( lvlBegin, lvlEnd, chaUp );
            // probe the NEW level's names; the shallowest level with any hit decides
            const auto [ found, multi ] = probeWalkLevel( lvlEnd, r.calleeName );
            if( multi )
            {
                return unionOnMulti ? &walkUnion : nullptr; // two distinct bases define the method at the same level → honest ambiguity
            }
            if( found != nullptr )
            {
                return found;
            }
            lvlBegin = lvlEnd;
        }
        return nullptr;
    }

    // ── CPP-BASE-BY-NAME: methodOnTypeOrBases' walk for the C family, under BaseWalkGuard (the rules are stated there) ──────────
    // does fieldWalk[ at ] declare `callee` with no body — one of the classes the walk means there, or (by name) any class of
    // that name? A base the walk could not bind answers false: which class's declaration it would be is not known.
    bool declaresBodiless( std::size_t at, std::string_view callee ) const
    {
        return declaresBodiless( fieldWalk[ at ], walkMeant[ at ], callee );
    }
    bool declaresBodiless( std::string_view name, const MeantClasses& meant, std::string_view callee ) const
    {
        const ClassIdentity& ids = baseGuard->ids;
        if( meant.unbound )
        {
            return false;
        }
        const auto declaredBy = [ & ]( NodeId cls )
        {
            buildShadowKey( guardKey, cls, callee );
            return ids.declaredIn.find( guardKey ) != ids.declaredIn.end();
        };
        if( !meant.ids.empty() )
        {
            return std::ranges::any_of( meant.ids, declaredBy );
        }
        guardKey.assign( name );
        const auto named = ids.classesByName.find( guardKey );
        if( named == ids.classesByName.end() )
        {
            return false;
        }
        return std::ranges::any_of( named->second, declaredBy );   // declaredBy rewrites guardKey: the map entry does not move
    }

    // the innermost name of a written scope: `Http` for `Envoy::Http`, `Base` for `ns::Base<T>`, "" for none
    static std::string_view innermostScopeName( std::string_view scope ) noexcept
    {
        const std::size_t sep = lastTwoTopLevelSeparators( scope ).second;
        scope = sep == std::string_view::npos ? scope : scope.substr( sep + 2 );
        return trimWs( scope.substr( 0, std::min( scope.size(), scope.find( '<' ) ) ) );
    }

    // (1) of meantBase: the ONE class of drawnBases the base clause of `d` names by its scope, as C++ reads the clause; kNoNode
    // when the scope evidence names none or several. A class symbol's own scope is its name, so a class's place is read from
    // class identity: the class it is nested in (byte spans), else the namespaces its FILE shows it defines things in
    // (ClassIdentity::fileNamespaces, the evidence nameableThroughQualifier claims by).
    //   * a QUALIFIED clause (`Http::FilterManager`, `AsyncClient::Request`): the qualifier's innermost name is a class — the
    //     candidate nested in a class of that name; or a namespace — the namespace-level candidate whose file shows it;
    //   * a BARE clause: lookup starts in the deriving class's own scope — the candidate nested in the same class as `d`,
    //     else the namespace-level candidate whose file shares a namespace with d's file.
    NodeId baseInClauseScope( NodeId d, const std::string& base ) const
    {
        buildShadowKey( guardKey, d, base );
        const auto written = baseGuard->baseQualifier.find( guardKey );
        return written != baseGuard->baseQualifier.end() ? baseInQualifierScope( innermostScopeName( written->second ) ) : baseInDerivingScope( d );
    }

    // the one class of drawnBases for which `inScope` holds; kNoNode for none or several
    template <class InScope>
    NodeId oneDrawnBase( InScope&& inScope ) const
    {
        NodeId      found = kNoNode;
        std::size_t count = 0;
        for( NodeId b : drawnBases )
        {
            if( inScope( b ) )
            {
                found = b;
                ++count;
            }
        }
        return count == 1 ? found : kNoNode;
    }

    // a QUALIFIED clause: `q` is the qualifier's innermost name — a class the candidate is nested in, else a namespace the
    // candidate's file shows (IdentityNarrower::namespaceLevelIn, the evidence Rule 2's qualifier claim stands on)
    NodeId baseInQualifierScope( std::string_view q ) const
    {
        const ClassIdentity& ids = baseGuard->ids;
        guardKey.assign( q );
        const bool qualifierIsClass = ids.classesByName.find( guardKey ) != ids.classesByName.end();
        return oneDrawnBase( [ & ]( NodeId b )
        {
            return qualifierIsClass ? IdentityNarrower::outerNameOf( b, ids ) == q : IdentityNarrower::namespaceLevelIn( b, q, ids, guardKey );
        } );
    }

    // a BARE clause: the deriving class's own scope
    NodeId baseInDerivingScope( NodeId d ) const
    {
        const ClassIdentity& ids   = baseGuard->ids;
        const NodeId         outer = ids.enclosingClass[ d ];
        const auto           sibling = [ & ]( NodeId b ) { return outer != kNoNode && ids.enclosingClass[ b ] == outer; };
        if( std::ranges::any_of( drawnBases, sibling ) )
        {
            return oneDrawnBase( sibling );
        }
        const std::uint32_t file = IdentityNarrower::fileOf( d, ids );
        return oneDrawnBase( [ & ]( NodeId b )
        {
            return ids.enclosingClass[ b ] == kNoNode && IdentityNarrower::filesShareNamespace( file, IdentityNarrower::fileOf( b, ids ), ids );
        } );
    }

    // BASE-EDGES-BY-DERIVED (lane PF2, 2026-11-21): the implementors map read backwards — derived class -> every (base, how it
    // was bound) edge drawn to it, ascending by base id (CSR, built once per guard). drawnAndStandingBases asked
    // whether the edge b -> d was drawn (a binary search in implementors[ b ]) for EVERY class b of the base's name: K x K binary searches per base name where a name repeats K
    // times (hundreds in llvm-project), the first-expansion cost left once the walks were kept. A derived class has a
    // handful of base edges; the classes of the name it is drawn to are those edges whose base is of that name.
    mutable std::size_t baseEdgePairs = 0;   // RIPWIRE_STATS `[mem] base_edges pairs=`: (derived, base) edges examined
    std::span<const std::pair<NodeId, std::uint8_t>> baseEdgesOf( NodeId d ) const
    {
        BaseEdgesByDerived& by = baseGuard->byDerived;
        by.built.ensure( [ & ] { buildBaseEdgesByDerived( *baseGuard ); } );
        if( std::size_t( d ) + 1 >= by.start.size() )
        {
            return {};
        }
        return std::span<const std::pair<NodeId, std::uint8_t>>( by.edge.data() + by.start[ d ], by.start[ d + 1 ] - by.start[ d ] );
    }
    static void buildBaseEdgesByDerived( const BaseWalkGuard& guard )
    {
        std::vector<std::uint32_t>&                   basesOfStart = guard.byDerived.start;
        std::vector<std::pair<NodeId, std::uint8_t>>& basesOfEdge  = guard.byDerived.edge;
        const std::vector<std::vector<NodeId>>&       kids  = guard.implementors;
        const std::vector<std::vector<std::uint8_t>>& bound = guard.bound;
        const std::size_t edgesOf = std::min( kids.size(), bound.size() );   // baseEdgeBound reads an edge only where both hold it
        std::size_t       ids     = kids.size();
        for( std::size_t b = 0; b < edgesOf; ++b )
        {
            for( NodeId d : kids[ b ] )
            {
                ids = std::max( ids, std::size_t( d ) + 1 );
            }
        }
        basesOfStart.assign( ids + 1, 0u );
        for( std::size_t b = 0; b < edgesOf; ++b )
        {
            for( NodeId d : kids[ b ] )
            {
                ++basesOfStart[ std::size_t( d ) + 1 ];
            }
        }
        for( std::size_t at = 1; at < basesOfStart.size(); ++at )
        {
            basesOfStart[ at ] += basesOfStart[ at - 1 ];
        }
        basesOfEdge.assign( basesOfStart.back(), {} );
        std::vector<std::uint32_t> fill( basesOfStart.begin(), basesOfStart.end() - 1 );
        for( std::size_t b = 0; b < edgesOf; ++b )   // ascending b, so each derived class's edges land ascending by base
        {
            for( std::size_t at = 0; at < kids[ b ].size(); ++at )
            {
                basesOfEdge[ fill[ kids[ b ][ at ] ]++ ] = { NodeId( b ), bound[ b ][ at ] };
            }
        }
    }

    // (2) of meantBase: the classes of this name the map draws d's clause to (drawnBases), and which of them it did not rule
    // out as the name collision (standingBases; BaseBound::Other). Both ascending, as baseClasses is (class identity lists a
    // name's classes in id order).
    // The shorter side is walked: d's own base edges (each looked up among the classes of the name), else the classes of the
    // name (each edge to d looked up in that class's implementors) — a class drawn to hundreds of namesakes of one base meets
    // a name with few classes the second way.
    void drawnAndStandingBases( NodeId d, std::span<const NodeId> baseClasses ) const
    {
        standingBases.clear();
        drawnBases.clear();
        const std::span<const std::pair<NodeId, std::uint8_t>> edges = baseEdgesOf( d );
        const auto keep = [ & ]( NodeId b, std::uint8_t how )
        {
            drawnBases.push_back( b );
            if( how != kBaseBoundOther )
            {
                standingBases.push_back( b );
            }
        };
        baseEdgePairs += std::min( edges.size(), baseClasses.size() );
        if( edges.size() <= baseClasses.size() )
        {
            for( const auto& [ b, how ] : edges )
            {
                if( rw::sortutil::binarySearch( baseClasses.begin(), baseClasses.end(), b ) )
                {
                    keep( b, how );
                }
            }
            return;
        }
        for( NodeId b : baseClasses )
        {
            const auto at = rw::sortutil::lowerBound( edges.begin(), edges.end(), b, []( const std::pair<NodeId, std::uint8_t>& e, NodeId id ) { return e.first < id; } );
            if( at != edges.end() && at->first == b )
            {
                keep( b, at->second );
            }
        }
    }

    // (3) of meantBase: the map proved none of standingBases (its include closure is the includer-relative one). The deriving
    // class's file may still SEE exactly one: its own file or a header it includes directly (an include written against an
    // include root, `"net/filter.h"`, read as a path suffix), else anywhere in its include closure (class identity's reading
    // and Rule 3's). One visible class is the base (standingBases is cut to it, true); none or two is unbound (false).
    bool bindByIncludes( NodeId d ) const
    {
        const ClassIdentity& ids  = baseGuard->ids;
        const std::uint32_t  file = IdentityNarrower::fileOf( d, ids );
        NodeId               direct = kNoNode, reached = kNoNode;
        std::size_t          directCount = 0, reachedCount = 0;
        for( NodeId b : standingBases )
        {
            const std::uint32_t baseFile = IdentityNarrower::fileOf( b, ids );
            if( baseFile == file || IdentityNarrower::includeNamesAsSuffix( { .fromFile = file, .defFile = baseFile }, ids ) )
            {
                direct = b;
                ++directCount;
            }
            if( identity.fileVisibleFrom( file, baseFile, ids ) || rule3Includes.contains( file, baseFile ) )
            {
                reached = b;
                ++reachedCount;
            }
        }
        const NodeId one = directCount == 1 ? direct : ( directCount == 0 && reachedCount == 1 ) ? reached : kNoNode;
        if( one != kNoNode )
        {
            standingBases.assign( 1, one );
        }
        return one != kNoNode;
    }

    // one deriving class's reading of the base name, into standingBases (drawnBases: every class the map drew it to). False
    // when the name stays several classes for it: unbound.
    bool bindBaseFor( NodeId d, const std::string& base, std::span<const NodeId> baseClasses ) const
    {
        drawnAndStandingBases( d, baseClasses );
        const NodeId inScope = drawnBases.size() > 1 ? baseInClauseScope( d, base ) : kNoNode;   // (1) the clause's own scope decides first, whatever the files say
        if( inScope != kNoNode )
        {
            standingBases.assign( 1, inScope );
        }
        return standingBases.size() <= 1 || bindByIncludes( d );
    }

    // meantBase when no class of the name is left standing for any deriving class: nullopt (not this walk's base) or the
    // by-name reading
    std::optional<MeantClasses> unjudgedBase( std::size_t parent, const std::string& base, std::span<const NodeId> from, bool drawn, bool baseDefined ) const
    {
        MeantClasses byName{ {}, walkMeant[ parent ].unbound };   // not const: the return below moves it
        if( drawn )
        {
            return std::nullopt;   // every edge drawn is the name collision: the evidence names a class the tree does not define here
        }
        if( walkMeant[ parent ].ids.empty() )
        {
            return byName;   // no edge either way (an alias, a base outside the tree): the name, as before
        }
        // a narrowed parent: only a base one of ITS classes writes is walked (a namesake's base clause is not this walk's)
        const ClassIdentity& ids     = baseGuard->ids;
        const bool           written = !baseDefined && std::ranges::any_of( from, [ & ]( NodeId d )
        {
            const auto up = ids.realUp.find( d );
            return up != ids.realUp.end() && std::ranges::find( up->second, std::string_view( base ) ) != up->second.end();
        } );
        return written ? std::optional<MeantClasses>( byName ) : std::nullopt;
    }

    // What the base name `base`, written by the class(es) fieldWalk[ parent ] means, is on this walk. nullopt: no class the
    // walk means derives from it (the clause belongs to a namesake of the parent, or its evidence names another class). An
    // empty id list is the by-name reading: one class of that name with nothing to judge it by, or no definition to judge from.
    std::optional<MeantClasses> meantBase( std::size_t parent, const std::string& base ) const
    {
        ++guardedWalkStats.meant;
        const ClassIdentity& ids       = baseGuard->ids;
        const auto           named     = ids.classesByName.find( base );
        guardKey.assign( fieldWalk[ parent ] );
        const auto           deriving  = ids.classesByName.find( guardKey );
        const bool           narrowedParent = !walkMeant[ parent ].ids.empty();
        const std::span<const NodeId> baseClasses = named == ids.classesByName.end() ? std::span<const NodeId>{} : std::span<const NodeId>( named->second.data(), named->second.size() );
        const std::span<const NodeId> from = narrowedParent                      ? std::span<const NodeId>( walkMeant[ parent ].ids.data(), walkMeant[ parent ].ids.size() )
                                           : deriving == ids.classesByName.end() ? std::span<const NodeId>{}
                                                                                 : std::span<const NodeId>( deriving->second.data(), deriving->second.size() );
        if( from.empty() || ( baseClasses.size() < 2 && !narrowedParent ) )
        {
            return MeantClasses{ {}, walkMeant[ parent ].unbound };   // nothing to tell apart, or no deriving definition to judge by: the name, as before
        }
        MeantClasses meant;
        bool         drawn = false;   // the map draws an edge from a deriving class to a class of this name
        for( NodeId d : from )
        {
            meant.unbound = !bindBaseFor( d, base, baseClasses ) || meant.unbound;
            drawn         = drawn || !drawnBases.empty();
            for( NodeId b : standingBases )
            {
                if( std::ranges::find( meant.ids, b ) == meant.ids.end() )
                {
                    meant.ids.push_back( b );
                }
            }
        }
        if( meant.ids.empty() )
        {
            return unjudgedBase( parent, base, from, drawn, !baseClasses.empty() );
        }
        meant.unbound = meant.unbound || walkMeant[ parent ].unbound;   // above a base nothing could bind, nothing is bound either
        std::sort( meant.ids.begin(), meant.ids.end() );
        if( !narrowedParent && !meant.unbound && meant.ids.size() == baseClasses.size() )
        {
            meant.ids.clear();   // every class of the name is some deriving class's own base: the name says the same
        }
        return meant;
    }

    // MEANT-MEMO (lane PF2, 2026-11-21): meantBase reads only the parent's NAME, the parent's reading (walkMeant: its ids and
    // unbound flag) and the base name — every other input is fixed once baseGuard is set — so its answer is kept under exactly
    // that key. Walks from different roots meet the same parents (every class deriving from a shared base reaches its
    // bases), and each meantBase pairs every class of the parent's name with the base's (the cone expansions' cost on
    // llvm-project/clang). `meantAsks` counts the asks; guardedWalkStats.meant the answers computed.
    mutable HashMap<std::string, std::optional<MeantClasses>> meantMemo;
    mutable const BaseWalkGuard*                              meantMemoFor = nullptr;
    mutable std::string                                       meantKey;
    mutable std::size_t                                       meantAsks = 0;
    std::optional<MeantClasses> meantBaseKept( std::size_t parent, const std::string& base ) const
    {
        ++meantAsks;
        if( meantMemoFor != baseGuard )
        {
            meantMemo.clear();
            meantMemoFor = baseGuard;
        }
        const MeantClasses& reading = walkMeant[ parent ];
        meantKey.assign( fieldWalk[ parent ] ).push_back( '\0' );
        meantKey.append( base ).push_back( reading.unbound ? '1' : '0' );
        for( NodeId id : reading.ids )
        {
            meantKey.append( reinterpret_cast<const char*>( &id ), sizeof( id ) );
        }
        if( const auto hit = meantMemo.find( meantKey ); hit != meantMemo.end() )
        {
            return hit->second;
        }
        std::optional<MeantClasses> meant = meantBase( parent, base );
        meantMemo.emplace( meantKey, meant );   // meantBase rewrote guardKey, never meantKey
        return meant;
    }

    // Where the walk already holds the name `base`, for a new reading `meant` of it. A name is visited once BY NAME; as
    // classes, once per class: `Http::ActiveClient : ConnectionPool::ActiveClient` reaches the second class of the name the
    // first entry does not mean, so the classes an earlier entry holds are cut from `meant`. `covered`: nothing new is left
    // (visited by name — cycles too — or every class already held). Returns the entry of the level being built (from
    // `lvlEnd` on) that holds the name, else fieldWalk.size().
    std::size_t placeOfBase( std::string_view base, MeantClasses& meant, std::size_t lvlEnd, bool& covered ) const
    {
        std::size_t sameLevel = fieldWalk.size();
        for( std::size_t at = 0; at < fieldWalk.size() && !covered; ++at )
        {
            if( fieldWalk[ at ] != base )
            {
                continue;
            }
            const MeantClasses& have = walkMeant[ at ];
            if( have.ids.empty() || meant.ids.empty() )
            {
                covered = at < lvlEnd || have.ids.empty();
            }
            else
            {
                meant.ids.erase( std::remove_if( meant.ids.begin(), meant.ids.end(), [ & ]( NodeId c ) { return std::ranges::find( have.ids, c ) != have.ids.end(); } ),
                                 meant.ids.end() );
                covered = meant.ids.empty();
            }
            sameLevel = at >= lvlEnd ? at : sameLevel;
        }
        return sameLevel;
    }

    // one entry of the level being built for what two parents mean by the name (by name when either says so)
    static void mergeIntoLevel( MeantClasses& have, const MeantClasses& meant, bool covered )
    {
        have.unbound = have.unbound || meant.unbound;
        if( covered )
        {
            return;
        }
        if( meant.ids.empty() )
        {
            have.ids.clear();
            return;
        }
        have.ids.insert( have.ids.end(), meant.ids.begin(), meant.ids.end() );
        std::sort( have.ids.begin(), have.ids.end() );
    }

    // expandWalkLevel under the guard: the same names in the same order, minus the bases meantBase refuses; walkMeant kept
    // parallel
    void expandGuardedLevel( std::size_t lvlBegin, std::size_t lvlEnd, const HashMap<std::string, std::vector<std::string>>& chaUp,
                             std::size_t nameCap = kFieldWalkCap ) const
    {
        for( std::size_t i = lvlBegin; i < lvlEnd; ++i )
        {
            guardKey.assign( fieldWalk[ i ] );
            const auto uit = chaUp.find( guardKey );
            for( const std::string& base : ( uit == chaUp.end() ? std::span<const std::string>{} : std::span<const std::string>( uit->second ) ) )
            {
                std::optional<MeantClasses> meant = meantBaseKept( i, base );
                if( !meant.has_value() )
                {
                    continue;
                }
                bool              covered   = false;
                const std::size_t sameLevel = placeOfBase( base, *meant, lvlEnd, covered );
                if( sameLevel < fieldWalk.size() )
                {
                    mergeIntoLevel( walkMeant[ sameLevel ], *meant, covered );
                    continue;
                }
                if( covered )
                {
                    continue;
                }
                if( fieldWalk.size() >= nameCap )
                {
                    return;
                }
                fieldWalk.push_back( base );
                walkMeant.push_back( std::move( *meant ) );
            }
        }
    }

    // one guarded level's probe: probeWalkLevel, with each hit cut to the definitions a class the walk means owns. `hits`
    // counts the hitting base names, `unbound` reports a hit through a base name no evidence could bind to one class.
    struct GuardedProbe
    {
        const rw::SmallVec<NodeId, 2>* found   = nullptr;
        std::size_t                    hits    = 0;
        bool                           unbound = false;
    };
    GuardedProbe probeGuardedLevel( std::size_t lvlEnd, std::string_view callee ) const
    {
        const ClassIdentity& ids = baseGuard->ids;
        GuardedProbe         out;
        walkUnion.clear();
        for( std::size_t i = lvlEnd; i < fieldWalk.size(); ++i )
        {
            const rw::SmallVec<NodeId, 2>* defs = definitionsIn( fieldWalk[ i ], callee );
            if( defs == nullptr )
            {
                continue;
            }
            const MeantClasses& meant  = walkMeant[ i ];
            const std::size_t   before = walkUnion.size();
            guardKey.assign( fieldWalk[ i ] );
            const auto          named  = ids.classesByName.find( guardKey );
            for( NodeId d : *defs )
            {
                const bool owned = meant.ids.empty() || std::ranges::any_of( meant.ids, [ & ]( NodeId cls )
                {
                    return identity.ownedBy( d, cls, named == ids.classesByName.end() ? nullptr : &named->second, ids );
                } );
                if( owned )
                {
                    walkUnion.push_back( d );
                }
            }
            if( walkUnion.size() == before )
            {
                continue;   // every definition of that spelling belongs to a namesake the walk does not mean
            }
            ++out.hits;
            out.unbound = out.unbound || meant.unbound;
            out.found   = ( out.hits == 1 && walkUnion.size() == defs->size() ) ? defs : &walkUnion;
        }
        return out;
    }

    // FE-B's ladder proof (graph.h ladderProves) reads a by-name cone too: a candidate whose owner's NAME is among the caller
    // class's bases is "what the language's own lookup reaches", and is printed resolved. Under the guard that holds only when
    // the walk reaches that name as a class the candidate belongs to: `Net::Session : Manager` does not reach Http::Manager's
    // members. `cls` is the caller's class and `owner` the candidate's (already in cls's by-name cone, and not cls itself).
    // The whole guarded closure of one class is kept for the next call (calls arrive caller by caller); kConeNameCap is
    // ReceiverEvidence::kWalkCap, the cone's own bound. A closure the cap cut, or a name it never reached, proves nothing.
    static constexpr std::size_t kConeNameCap = 64;
    // CONE-MEMO (lane PF2, 2026-11-21): calls arrive caller by caller, but a bare call asks its caller's class cone
    // (bareCallMemberDeclared) and the ladder proof the candidate's caller's — on llvm-project/clang the kept closure switched
    // class often enough that re-expanding it (meantBase's class x class pairing, up to kConeNameCap names) was the next
    // hotspot after GUARDED-WALK-MEMO. Every closure is kept per class name (the same fixed inputs as guardedWalks), and a
    // switch copies the kept one into coneNames / coneMeant, which hold exactly what the expansion left.
    struct KeptCone
    {
        std::vector<std::string_view> names;   // [0], the class itself, is coneOf on every switch
        std::vector<MeantClasses>     meant;
    };
    mutable HashMap<std::string, KeptCone> keptCones;
    mutable const BaseWalkGuard*           keptConesFor = nullptr;

    void keepGuardedCone( std::string_view cls, const HashMap<std::string, std::vector<std::string>>& chaUp ) const
    {
        if( coneOf == cls && !coneNames.empty() )
        {
            return;
        }
        if( keptConesFor != baseGuard )
        {
            keptCones.clear();
            keptConesFor = baseGuard;
        }
        coneOf.assign( cls );
        const auto [ kept, inserted ] = keptCones.try_emplace( coneOf );
        if( !inserted )
        {
            coneNames.assign( kept->second.names.begin(), kept->second.names.end() );
            coneNames.front() = coneOf;
            coneMeant = kept->second.meant;
            return;
        }
        expandGuardedCone( cls, chaUp );
        kept->second.names.assign( coneNames.begin(), coneNames.end() );
        kept->second.names.front() = std::string_view{};
        kept->second.meant = coneMeant;
    }
    void expandGuardedCone( std::string_view cls, const HashMap<std::string, std::vector<std::string>>& chaUp ) const
    {
        ++guardedWalkStats.cones;
        fieldWalk.clear();
        fieldWalk.push_back( cls );
        walkMeant.assign( 1, MeantClasses{} );
        for( std::size_t lvlBegin = 0; lvlBegin < fieldWalk.size(); )
        {
            const std::size_t lvlEnd = fieldWalk.size();
            expandGuardedLevel( lvlBegin, lvlEnd, chaUp, kConeNameCap );
            lvlBegin = lvlEnd;
        }
        coneNames.assign( fieldWalk.begin(), fieldWalk.end() );
        coneNames.front() = coneOf;   // the root's view was the caller's: keep the kept copy's
        coneMeant = walkMeant;
    }
    bool guardedConeOwns( std::string_view cls, std::string_view owner, NodeId def, const HashMap<std::string, std::vector<std::string>>& chaUp ) const
    {
        PROFILE_SCOPE_DESCRIBE( "buildGraph/3c: guarded cone ownership (guardedConeOwns)" );
        keepGuardedCone( cls, chaUp );
        const ClassIdentity& ids = baseGuard->ids;
        guardKey.assign( owner );
        const auto named   = ids.classesByName.find( guardKey );
        bool       reached = false;
        for( std::size_t at = 0; at < coneNames.size(); ++at )
        {
            if( coneNames[ at ] != owner )
            {
                continue;
            }
            reached = true;
            const MeantClasses& meant = coneMeant[ at ];
            if( meant.unbound )
            {
                coneUnbound = true;
                continue;
            }
            if( meant.ids.empty() || std::ranges::any_of( meant.ids, [ & ]( NodeId c )
                { return identity.ownedBy( def, c, named == ids.classesByName.end() ? nullptr : &named->second, ids ); } ) )
            {
                return true;
            }
        }
        coneUnbound = coneUnbound || ( !reached && coneNames.size() >= kConeNameCap );   // the cap cut the closure: the name may be beyond it
        return false;
    }

    // is a symbol's written scope a class's (its innermost name is a class the tree defines), not a namespace's or none?
    bool scopeNamesClass( std::string_view scope ) const
    {
        guardKey.assign( innermostScopeName( scope ) );
        return !guardKey.empty() && baseGuard->ids.classesByName.find( guardKey ) != baseGuard->ids.classesByName.end();
    }

    // does class `cls`, or a class its guarded base closure reaches, declare `callee` with no body? Then a bare call of that
    // name inside the class is the member (a pure virtual its subclasses define), and no free function is what lookup finds.
    bool guardedConeDeclares( std::string_view cls, std::string_view callee, const HashMap<std::string, std::vector<std::string>>& chaUp ) const
    {
        keepGuardedCone( cls, chaUp );
        std::size_t at = 0;
        return std::ranges::any_of( coneNames, [ & ]( std::string_view name ) { return declaresBodiless( name, coneMeant[ at++ ], callee ); } );
    }

    // ladderProves' three questions under the guard, kept here so the resolve loop reads them as one call each.
    // (a) `byName` is the by-name cone's answer (ReceiverEvidence::inCone: `owner` is `cls` or one of its bases); for the C
    //     family the guard must also bind candidate `c` to a class the walk from `cls` reaches.
    bool coneProves( bool byName, Lang lang, std::string_view cls, std::string_view owner, NodeId c ) const
    {
        if( !byName || owner == cls || baseGuard == nullptr || !extent::inSet( extent::kHeadRuleLangs, lang ) )
        {
            return byName;
        }
        return guardedConeOwns( cls, owner, c, baseGuard->chaUp );
    }
    // (b) a bare call's candidate with no owning class is a free / top-level function the call reaches — unless the caller's
    //     class or a base declares the name with no body (this question): C++ finds that member first, and its bodies are the
    //     subclasses', which no lookup from here proves. `declared` memoises that per call (-1 unread). Then only a member of a
    //     class the owner table could not name (`struct Outer::Inner { void start(); }`: scopeNamesClass of the candidate's
    //     scope, which the resolve loop keeps per symbol) stays proven, being no free function: as before.
    bool bareCallMemberDeclared( std::int8_t& declared, const Reference& ref, std::string_view cls ) const
    {
        if( declared < 0 )
        {
            declared = !cls.empty() && baseGuard != nullptr && extent::inSet( extent::kHeadRuleLangs, ref.lang ) && guardedConeDeclares( cls, ref.calleeName, baseGuard->chaUp ) ? 1 : 0;
        }
        return declared != 0;
    }
    // (c) a candidate sat behind a base nothing could bind (coneUnbound, set by guardedConeOwns since the caller reset it):
    //     the call may mean that member, so no other candidate is the proven one — `proved` is emptied and every candidate
    //     stays, hedged.
    template <class Proved>
    void dropProvedIfUnbound( Proved& proved ) const
    {
        if( coneUnbound )
        {
            proved.clear();
        }
    }

    // does a level of the guarded walk (fieldWalk from `lvlEnd` on) declare `callee` with no body?
    bool levelDeclaresBodiless( std::size_t lvlEnd, std::string_view callee ) const
    {
        std::size_t at = lvlEnd;
        return std::any_of( walkMeant.begin() + std::ptrdiff_t( lvlEnd ), walkMeant.end(),
                            [ & ]( const MeantClasses& meant ) { return declaresBodiless( fieldWalk[ at++ ], meant, callee ); } );
    }

    // GUARDED-WALK-MEMO (lane PF2, 2026-11-21; test/guardedwalkcheck.sh). One level's expansion asks meantBase of every base
    // name, and meantBase pairs every class of the deriving NAME with every class of the base NAME (drawnAndStandingBases),
    // so where a name repeats across files a level costs (classes of the name)^2 — and guardedBaseWalk re-expanded the walk
    // on every call: calls x K^2. A cold llvm-project map sat in that loop on one core for 10+ minutes. The levels are a
    // function of the root name alone (chaUp, the implementors map and class identity are fixed once baseGuard is set; the
    // probe never writes fieldWalk or walkMeant, and an expansion only writes the level it builds), so each root's levels are
    // KEPT as they are first expanded: a call replays the kept levels into the same scratch and expands — and keeps — only a
    // level no earlier call reached. fieldWalk / walkMeant therefore hold exactly what the per-call expansion left at every
    // probe, so every answer is unchanged byte for byte, and no level is expanded twice. Only a walk over baseGuard->chaUp is
    // kept; a walk over any other table expands per call, as before.
    //
    // GUARDED-ANSWER-MEMO (lane PF3, 2026-11-21; test/guardedwalkcheck.sh GW). With the levels kept, each call still replayed
    // them and probed every level it reached (probeGuardedLevel: every definition of the callee on a level against every
    // class the walk means there, ownedBy) and the bodiless-declaration tests — per CALL, while the answer reads only the
    // root's kept levels (fixed), the callee and the two flags: 746,173 calls over 32,084 roots on llvm-project, ~7% of its
    // resolve loop at 8f06b3398. So the answer is kept on the root's walk per ( callee, skipSelf, unionOnMulti ): what it
    // returned (nullptr, a canonByName list, or the level union) and the scratch it left — fieldWalk / walkMeant up to the
    // level it stopped at (the kept levels themselves) and walkUnion as the last probe left it — which a replay restores, so
    // a caller sees exactly what the walk would have left.
    struct GuardedAnswer
    {
        enum class Kind : std::uint8_t { Null, Defs, Union };
        Kind                           kind    = Kind::Null;
        const rw::SmallVec<NodeId, 2>* defs    = nullptr;   // Kind::Defs: canonByName's list
        std::uint32_t                  walkEnd = 1;         // fieldWalk.size() at the return
        bool                           probed  = false;     // a probe ran (walkUnion is its result); false: walkUnion untouched
        rw::SmallVec<NodeId, 2>        unionLeft;           // walkUnion as the last probe left it
    };
    struct GuardedWalk
    {
        std::vector<std::string_view> names{ std::string_view{} };   // the kept levels' fieldWalk (views into chaUp's strings; [0], the root, is each call's own)
        std::vector<MeantClasses>     meant{ MeantClasses{} };       // walkMeant, parallel
        std::vector<std::uint32_t>    levelEnds{ 1 };                // fieldWalk.size() before the first expansion and after each kept one
        HashMap<std::string, GuardedAnswer> answers;                 // GUARDED-ANSWER-MEMO: "<s><u>callee" -> the call's answer
    };
    mutable std::string guardedAnswerKey;
    mutable HashMap<std::string, GuardedWalk> guardedWalks;              // root name -> its kept levels
    mutable const BaseWalkGuard*              guardedWalksFor = nullptr;   // the guard the kept levels were expanded under
    mutable std::string                       guardedWalkKey;

    // the kept levels of `typeName`'s walk over chaUp — nullptr for a table other than baseGuard->chaUp, whose walk is expanded
    // per call (counted as a walk each time)
    GuardedWalk* keptWalkFor( std::string_view typeName, const HashMap<std::string, std::vector<std::string>>& chaUp ) const
    {
        if( &chaUp != &baseGuard->chaUp )
        {
            ++guardedWalkStats.walks;
            return nullptr;
        }
        return &guardedWalkOf( typeName );
    }
    GuardedWalk& guardedWalkOf( std::string_view typeName ) const
    {
        if( guardedWalksFor != baseGuard )
        {
            guardedWalks.clear();
            guardedWalksFor = baseGuard;
        }
        guardedWalkKey.assign( typeName );
        const auto [ it, inserted ] = guardedWalks.try_emplace( guardedWalkKey );
        guardedWalkStats.walks += inserted ? 1 : 0;
        return it->second;   // nothing inserts into guardedWalks until the caller is done with it
    }

    // the `level`-th expansion of a walk whose scratch holds levels 0..level-1 (fieldWalk[ lvlBegin, lvlEnd ) is the last):
    // replayed from `walk` when a call reached it before, else expanded here and kept (no `walk`: expanded, not kept)
    void guardedLevel( GuardedWalk* walk, std::size_t level, std::size_t lvlBegin, std::size_t lvlEnd,
                       const HashMap<std::string, std::vector<std::string>>& chaUp ) const
    {
        if( walk != nullptr && level < walk->levelEnds.size() )
        {
            const std::size_t to = walk->levelEnds[ level ];
            fieldWalk.insert( fieldWalk.end(), walk->names.begin() + std::ptrdiff_t( lvlEnd ), walk->names.begin() + std::ptrdiff_t( to ) );
            walkMeant.insert( walkMeant.end(), walk->meant.begin() + std::ptrdiff_t( lvlEnd ), walk->meant.begin() + std::ptrdiff_t( to ) );
            return;
        }
        PROFILE_SCOPE_DESCRIBE( "buildGraph/3: guarded base walk, a level no call reached before (GUARDED-WALK-MEMO)" );
        expandGuardedLevel( lvlBegin, lvlEnd, chaUp );
        if( walk != nullptr )
        {
            walk->names.insert( walk->names.end(), fieldWalk.begin() + std::ptrdiff_t( lvlEnd ), fieldWalk.end() );
            walk->meant.insert( walk->meant.end(), walkMeant.begin() + std::ptrdiff_t( lvlEnd ), walkMeant.end() );
            walk->levelEnds.push_back( std::uint32_t( fieldWalk.size() ) );
        }
    }

    const rw::SmallVec<NodeId, 2>* guardedBaseWalk( std::string_view typeName, const Reference& r, const HashMap<std::string, std::vector<std::string>>& chaUp,
                                                    bool skipSelf, bool unionOnMulti ) const
    {
        ++guardedWalkStats.calls;
        GuardedWalk* const memo = keptWalkFor( typeName, chaUp );
        if( memo == nullptr )
        {
            return guardedBaseWalked( typeName, r.calleeName, chaUp, skipSelf, unionOnMulti, nullptr );
        }
        guardedAnswerKey.assign( 1, skipSelf ? 's' : '-' ).append( 1, unionOnMulti ? 'u' : '-' ).append( r.calleeName );
        if( const auto kept = memo->answers.find( guardedAnswerKey ); kept != memo->answers.end() )
        {
            ++guardedWalkStats.answered;
            return replayGuardedAnswer( kept->second, *memo, typeName );
        }
        const rw::SmallVec<NodeId, 2>* found = guardedBaseWalked( typeName, r.calleeName, chaUp, skipSelf, unionOnMulti, memo );
        GuardedAnswer answer;
        answer.kind    = found == nullptr ? GuardedAnswer::Kind::Null : found == &walkUnion ? GuardedAnswer::Kind::Union : GuardedAnswer::Kind::Defs;
        answer.defs    = answer.kind == GuardedAnswer::Kind::Defs ? found : nullptr;
        answer.walkEnd = std::uint32_t( fieldWalk.size() );
        answer.probed  = guardedProbed;
        if( guardedProbed )
        {
            answer.unionLeft = walkUnion;
        }
        memo->answers.emplace( guardedAnswerKey, std::move( answer ) );
        return found;
    }
    // a kept answer's return and the scratch the walk left: fieldWalk / walkMeant through the level it stopped at, walkUnion
    const rw::SmallVec<NodeId, 2>* replayGuardedAnswer( const GuardedAnswer& answer, const GuardedWalk& memo, std::string_view typeName ) const
    {
        ENSURES( answer.walkEnd <= memo.names.size() && answer.walkEnd <= memo.meant.size(), "a kept answer stops inside its root's kept levels" );
        fieldWalk.assign( memo.names.begin(), memo.names.begin() + std::ptrdiff_t( answer.walkEnd ) );
        fieldWalk[ 0 ] = typeName;
        walkMeant.assign( memo.meant.begin(), memo.meant.begin() + std::ptrdiff_t( answer.walkEnd ) );
        if( answer.probed )
        {
            walkUnion = answer.unionLeft;
        }
        switch( answer.kind )
        {
            case GuardedAnswer::Kind::Defs:  return answer.defs;
            case GuardedAnswer::Kind::Union: return &walkUnion;
            case GuardedAnswer::Kind::Null:  break;
        }
        return nullptr;
    }
    mutable bool guardedProbed = false;   // guardedBaseWalked: did a level probe run (and so set walkUnion)
    // the guarded walk itself (unkept answer); `memo`: the root's kept levels, or null (a walk over another table)
    const rw::SmallVec<NodeId, 2>* guardedBaseWalked( std::string_view typeName, std::string_view callee, const HashMap<std::string, std::vector<std::string>>& chaUp,
                                                      bool skipSelf, bool unionOnMulti, GuardedWalk* const memo ) const
    {
        guardedProbed = false;
        fieldWalk.clear();
        fieldWalk.push_back( typeName );
        walkMeant.assign( 1, MeantClasses{} );
        if( !skipSelf && declaresBodiless( 0, callee ) )
        {
            return nullptr;   // the type itself declares the callee with no body: lookup ends here, and no base's body is the call's
        }
        std::size_t lvlBegin = 0, level = 0;
        while( lvlBegin < fieldWalk.size() )
        {
            const std::size_t lvlEnd = fieldWalk.size();
            guardedLevel( memo, ++level, lvlBegin, lvlEnd, chaUp );
            const GuardedProbe probe = probeGuardedLevel( lvlEnd, callee );
            guardedProbed            = true;
            if( probe.unbound )
            {
                return nullptr;   // the base that defines it is one of two same-named classes and nothing says which
            }
            if( probe.hits > 1 )
            {
                return unionOnMulti ? &walkUnion : nullptr;
            }
            if( probe.found != nullptr || levelDeclaresBodiless( lvlEnd, callee ) )
            {
                return probe.found;   // the hit — or nullptr: a base declares it with no body (a pure virtual), and the nearest declaration wins
            }
            lvlBegin = lvlEnd;
        }
        return nullptr;
    }

    // Rule 1, the BASE WALK (docs/EVALS.md "Phase 5", mechanism 2 — the `IERS_B.open()` base walk applied to the
    // caller's OWN class). The same three shapes Rule 1 owns — `this->m()` / `self.m()`, a bare C-family `m()`
    // inside a member function — when the enclosing class defines NO `m`: walk its direct bases level by level
    // (methodOnTypeOrBases, Rules 2b/2c's discipline: the shallowest level with exactly one hitting base decides,
    // two at one level refuse). Plus the fourth shape this phase adds, `super().m()` (RecvKind::SuperObj), which
    // walks the bases ONLY — `super()` never names the class itself. A miss returns nullptr: for this/self/bare
    // the ladder is unchanged (a `self.m()` may dispatch DOWNWARD to a subclass override; the cone filter owns
    // that), for `super()` the CALLER applies the `@external` veto (the MRO left the indexed tree). Never invents:
    // every id returned is a real `Base::m` definition in canonByName.
    // `chaUpDeclared` = the direct bases in DECLARATION order (graph.h): for `super()` the FIRST declared base
    // that defines the callee wins (Python's MRO puts the first base's chain first — the mixin-before-base
    // idiom `class FlatLambdaCDM(FlatFLRWMixin, LambdaCDM)`); only when no direct base defines it does the
    // breadth-first walk continue into the deeper levels, returning the union of a multi-base level as an
    // honest split (C3 beyond the direct level is not modelled — disclosed).
    const rw::SmallVec<NodeId, 2>* rule1BaseWalk( const Reference& r, const std::string& callerScope,
                                                  const HashMap<std::string, std::vector<std::string>>& chaUp,
                                                  const HashMap<std::string, std::vector<std::string>>& chaUpDeclared ) const
    {
        if( callerScope.empty() || !r.qualifier.empty() )
        {
            return nullptr;   // no enclosing class to walk from / an explicit `A::m()` is canonical territory
        }
        const bool isSuper    = ( r.recv == RecvKind::SuperObj );
        const bool isThisSelf = ( r.recv == RecvKind::ThisObj );
        const bool bareCish   = ( r.recv == RecvKind::None ) && ( r.lang == Lang::Cpp || r.lang == Lang::ObjC || r.lang == Lang::Ruby );   // Ruby: implicit self (see rule1ClassMember)
        if( !isSuper && !isThisSelf && !bareCish )
        {
            return nullptr;
        }
        if( isSuper )
        {
            if( const auto dit = chaUpDeclared.find( callerScope ); dit != chaUpDeclared.end() )
            {
                for( const std::string& base : dit->second )
                {
                    keyScope.clear();
                    keyScope.append( base ).append( "::" ).append( r.calleeName );
                    if( const auto it = canonByName.find( keyScope ); it != canonByName.end() && it->second.size() != 0 )
                    {
                        return &it->second;   // the first DECLARED direct base defining the callee — MRO order
                    }
                }
            }
        }
        return methodOnTypeOrBases( callerScope, r, chaUp, /*skipSelf=*/ isSuper, /*unionOnMulti=*/ isSuper );
    }

    static constexpr std::size_t kFieldWalkCap = 16;   // total visited names — bounds depth and width together (methodOnTypeOrBases, memberFieldHides and fieldEntryAt)

    // Rule 2c's member-field veto set: "<Owner>#<field>" for every C/C++ member in the field side table (IngestResult::fields). That
    // table, not Rule 2b's fieldTypeByClass, because it holds EVERY declarator shape: the S5-E compose capture records no type for
    // `std::unique_ptr<Widget> Reader;`, the llvm shape this veto exists for. Owner is the scope's final segment — the keying of
    // Symbol::scope and chaUp — so same-named classes pool their members: a collision can only add a refusal, never a narrow. Python
    // attributes stay out: a Python method reaches one only through `self.`, so a bare `Interval.validate()` always names the class.
    static HashMap<std::string, char> memberFieldNames( const IngestResult& ing )
    {
        HashMap<std::string, char> names;
        names.reserve( ing.fields.size() );
        std::string key;
        for( const Symbol& f : ing.fields )
        {
            if( ( f.lang != Lang::Cpp && f.lang != Lang::C ) || f.scope.empty() || f.name.empty() )
            {
                continue;
            }
            std::string_view owner( f.scope );
            if( const std::size_t cut = owner.rfind( "::" ); cut != std::string_view::npos )
            {
                owner.remove_prefix( cut + 2 );
            }
            key.assign( owner ).push_back( '#' );
            key.append( f.name );
            names.try_emplace( key, '\0' );
        }
        return names;
    }

    // True ⇒ `name` is a member field of `callerScope`'s class or of a class up its chaUp bases, breadth-first. C++ lookup inside a
    // member function finds a member of the class or a base before any namespace-scope class, so such a token is the member and
    // never the class it is spelled like. A walk stopped by the cap with a base unvisited answers true as well: a narrow that cannot
    // prove the name unshadowed is withheld, never guessed. Reuses fieldWalk / keyScope / keyBind — it returns before the caller's
    // methodOnTypeOrBases clears them.
    bool memberFieldHides( std::string_view callerScope, std::string_view name, const HashMap<std::string, char>& memberFields,
                           const HashMap<std::string, std::vector<std::string>>& chaUp ) const
    {
        if( const std::size_t cut = callerScope.rfind( "::" ); cut != std::string_view::npos )
        {
            callerScope.remove_prefix( cut + 2 );
        }
        fieldWalk.clear();
        fieldWalk.push_back( callerScope );
        for( std::size_t walkIndex = 0; walkIndex < fieldWalk.size(); ++walkIndex )
        {
            keyBind.assign( fieldWalk[ walkIndex ] ).push_back( '#' );
            keyBind.append( name );
            if( memberFields.find( keyBind ) != memberFields.end() )
            {
                return true;
            }
            keyScope.assign( fieldWalk[ walkIndex ] );
            const auto uit = chaUp.find( keyScope );
            if( uit == chaUp.end() )
            {
                continue;
            }
            for( const std::string& base : uit->second )
            {
                if( std::find( fieldWalk.begin(), fieldWalk.end(), std::string_view( base ) ) != fieldWalk.end() )
                {
                    continue;
                }
                if( fieldWalk.size() >= kFieldWalkCap )
                {
                    return true;   // an unvisited base could declare the member — refuse rather than guess
                }
                fieldWalk.push_back( base );
            }
        }
        return false;
    }

    // Rule 2c — CLASS-NAME receiver (docs/EVALS.md "Phase 4b"). `Cls.m(…)`, a static / classmethod call THROUGH
    // THE CLASS NAME, reaches the ladder as a named-receiver call with no local binding, so Rule 2 cannot fire
    // and the S6-C prior then hands the win to the CALLER's own class by the scope segment (astropy:
    // `_Interval.validate(v)` pinned to `ModelBoundingBox::validate`). The receiver token IS the type: resolve
    // the callee against it, then its direct bases (`IERS_B.open()` → `IERS::open`). Narrows ONLY when ALL hold:
    // (1) bare named-receiver call from a known def; (2) NO local binding of any kind for (fromSymbol, recvVar)
    // — a parameter/local named like the class shadows it, and an assignment to the name proves a variable just as
    // well (every record in Rule 2b's veto set, not only the declarations Rule 2b reads); (2m) for a C++/ObjC caller, NO
    // member field of that name in the caller's class or its bases (memberFieldHides: `Reader->read()` beside
    // `std::unique_ptr<SampleProfileReader> Reader;` is the member — test/clsrecvcheck.sh arms H-N); (3) recvVar
    // names an in-repo class-like definition (`classNames`: SymKind Class/Struct/Interface); (4) the class — or
    // exactly one base at the shallowest hit level — DEFINES the callee. Two same-named classes both defining it
    // keep BOTH candidates (an honest split). Any miss ⇒ nullptr. C++'s `Cls::m()` never arrives here (a qualifier).
    // Rule 2c's name evidence, bundled so the rule's signature reads as its conditions: every class-like definition NAME (3), every
    // local binding "<fromSymbol>#var" (2), every C/C++ member "<Owner>#field" (2m, memberFieldNames). Built per call from graph.h's
    // tables — three references, no copy.
    struct ClassNameRecvNames
    {
        const HashMap<std::string, char>& classNames;
        const HashMap<std::string, char>& localNames;
        const HashMap<std::string, char>& memberFields;
    };
    const rw::SmallVec<NodeId, 2>* rule2cClassNameRecv( const Reference& r, const std::string& callerScope, const ClassNameRecvNames& names,
                                                        const HashMap<std::string, std::vector<std::string>>& chaUp ) const
    {
        if( r.recv != RecvKind::NamedVar || r.recvVar.empty() || !r.qualifier.empty() || r.fromSymbol == kNoNode )
        {
            return nullptr; // (1) not a bare named-receiver call from a known def
        }
        if( names.classNames.find( r.recvVar ) == names.classNames.end() )
        {
            return nullptr; // (3) the receiver token names no class-like definition anywhere in the corpus
        }
        keyBind.clear();
        appendUint( keyBind, r.fromSymbol );
        keyBind.push_back( '#' );
        keyBind.append( r.recvVar );
        if( names.localNames.find( keyBind ) != names.localNames.end() )
        {
            return nullptr; // (2) a local / parameter of that name shadows the class
        }
        if( ( r.lang == Lang::Cpp || r.lang == Lang::ObjC ) && !callerScope.empty() && memberFieldHides( callerScope, r.recvVar, names.memberFields, chaUp ) )
        {
            return nullptr; // (2m) a member field of the caller's class or a base hides the class
        }
        return methodOnTypeOrBases( r.recvVar, r, chaUp );   // (4)
    }

    // L3 — the fn-pointer/callback binding visible at a bare call site `fn()`. The two tables are passed
    // per call (they live in buildGraph's FnPtrBindTables; keeping them out of the ctor keeps the Narrower
    // contract unchanged): varFn = "<fromSymbolId>#var" LOCAL bindings, varFnFile = "<fileId>#var"
    // file-scope bindings, "" = tombstone in both. Returns {bindingExists, target}: target == nullptr while
    // bindingExists ⇒ the binding is tombstoned (two different functions), lambda-bound, clobbered, or a
    // local-vs-file disagreement — the call is KNOWN-indirect and must resolve to NOTHING (the caller never
    // falls back to the bare-name ladder: a same-named global function would be a FALSE edge, because the
    // binding proves the call goes through the variable). Local scope is consulted first, then the
    // file-scope table; both bound but disagreeing → nullptr — the same "any two distinct reaching targets
    // → refuse" discipline Rule 2's type tombstone implements. A5 escape guard: a var whose ADDRESS is
    // taken (`indirect_mutate(&fn)` can retarget it invisibly) or that is REFERENCE-bound (`H& r = fn;`)
    // arrives here already tombstoned by ingest's clobber records — see buildFnPtrBindTables (graph.h).
    std::pair<bool, const std::string*> fnPtrBindingTarget( const Reference&                          r,
                                                            const HashMap<std::string, std::string>& varFn,
                                                            const HashMap<std::string, std::string>& varFnFile ) const
    {
        const std::string* localT = nullptr;
        const std::string* fileT  = nullptr;
        keyBind.clear();
        appendUint( keyBind, r.fromSymbol );
        keyBind.push_back( '#' );
        keyBind.append( r.calleeName );
        if( const auto lit = varFn.find( keyBind ); lit != varFn.end() )
        {
            localT = &lit->second;
        }
        keyBind.clear();
        appendUint( keyBind, r.fileId );
        keyBind.push_back( '#' );
        keyBind.append( r.calleeName );
        if( const auto fit = varFnFile.find( keyBind ); fit != varFnFile.end() )
        {
            fileT = &fit->second;
        }
        if( localT == nullptr && fileT == nullptr )
        {
            return { false, nullptr };
        }
        const std::string* tgt = ( localT != nullptr && fileT != nullptr )
                                     ? ( ( *localT == *fileT ) ? localT : nullptr )
                                     : ( localT != nullptr ? localT : fileT );
        if( tgt == nullptr || tgt->empty() || *tgt == kFnBindLambdaTarget )
        {
            return { true, nullptr };   // kFnBindClobberTarget never appears as a VALUE (mapped to "" at build)
        }
        return { true, tgt };
    }

    // B2.1 CHA-lite input: the call's receiver STATIC TYPE name, when it is KNOWN by the same conservative
    // signals Rule 1/Rule 2 consume — `this`/`self` (⇒ the caller's enclosing class = callerScope) or a
    // named receiver `x` with EXACTLY ONE non-tombstoned in-scope type binding (`x : Foo` ⇒ "Foo"). Returns
    // "" for every other shape (bare call, chained/complex receiver, ambiguous/unbound var) → the caller does
    // NOT run CHA-lite. Read-only over the same maps Rule 1/2 use; NEVER a guess (a tombstoned var ⇒ "").
    std::string_view receiverStaticType( const Reference& r, const std::string& callerScope ) const
    {
        if( !r.qualifier.empty() )
        {
            return {}; // explicit `A::m()` → canonical, not a receiver-typed call
        }
        if( r.recv == RecvKind::ThisObj )
        { // `this`/`self` → the enclosing class is the static type
            return callerScope.empty() ? std::string_view{} : std::string_view( callerScope );
        }
        if( r.recv == RecvKind::NamedVar && !r.recvVar.empty() && r.fromSymbol != kNoNode )
        {
            return recvVarTypeName( r );   // unbound, tombstoned or untyped-in-scope → "" → no CHA-lite
        }
        return {};
    }

    // Rule 2's receiver-VARIABLE type at one call site — the ONE lookup Rule 2 and CHA-lite share, so they can never
    // disagree about a receiver. A name with a ParamType declaration in this definition is answered LEXICALLY: the
    // innermost declaration whose scope covers the site decides, and only its own written type counts — a
    // parameter shadowed by an `auto` loop variable, a range-for variable read after its loop, and two declarations
    // with one scope all answer "" — and so does a type written in namespace `std` (`const std::map<K, V>&`, see
    // namesStdType). Every other name reads the flat varType table, where buildGraph tombstones a `std::` type the
    // same way ("" = tombstone).
    // KNOWN FLOOR, the span model's own: a range-for variable's span is the whole loop statement, so a same-named
    // outer variable used inside the loop's own range expression reads as the loop variable.
    std::string_view recvVarTypeName( const Reference& r ) const
    {
        return recvVarType( r ).name;
    }

    // prov="final-segment" for a FIELD (test/fieldnarrowcheck.sh arm r): whether the field Rule 2b narrowed on was declared
    // QUALIFIED. `store::Text body_; body_.size()` matched `Text` alone, exactly the guess finalSegmentTypeAt discloses for a
    // parameter or a local, so the edge must not read as uniquely resolved. Asked only for a site Rule 2b decided.
    bool fieldFinalSegmentAt( const Reference& r, const std::string& callerScope, const FieldRecvTables& fields ) const
    {
        const FlatRecvType* field = fieldEntryAt( r, callerScope, fields );
        return field != nullptr && field->writtenQualified && !field->type.empty();
    }

    // Rule 2b's "Class#field" entry for a named receiver, or nullptr: keyed by the caller scope's FINAL segment (Symbol::scope
    // is the bare class name for methods; a nested scope's last segment is the innermost class). Shared by the narrow and its
    // prov="final-segment" question, so the two cannot read different entries.
    // A class that declares no member of that name reads it from its bases (test/fieldnarrowcheck.sh arm w): C++ lookup of a bare
    // name inside a member function finds the class's own member first, then the bases'. The walk is breadth-first over chaUp
    // (final-segment names, like methodOnTypeOrBases), and the SHALLOWEST level with a base DECLARING the member decides: exactly
    // one such base, whose entry is returned. A member counts as declared when it is typed OR only in the field side table, so a
    // member whose type was not captured — in the class itself or at a level before the hit — hides the bases behind it and
    // answers nullptr, never a deeper base's type. Two declaring bases at one level (an ambiguous lookup) and a walk the cap
    // stopped with a base unvisited answer nullptr too: neither proves which member the name reaches.
    const FlatRecvType* fieldEntryAt( const Reference& r, const std::string& callerScope, const FieldRecvTables& fields ) const
    {
        return fieldEntryOf( r.recvVar, callerScope, fields );
    }
    // The same lookup for a member NAME the caller has as text (graph.h's std-field probe): no reference row, nothing interned.
    const FlatRecvType* fieldEntryOf( std::string_view member, const std::string& callerScope, const FieldRecvTables& fields ) const
    {
        std::string_view className( callerScope );
        if( const std::size_t cut = className.rfind( "::" ); cut != std::string_view::npos )
        {
            className.remove_prefix( cut + 2 );
        }
        if( const auto [ own, ownDeclared ] = declaredFieldAt( className, member, fields ); ownDeclared )
        {
            return own;   // the class's own member hides every base's — nullptr when its type was not captured
        }
        fieldWalk.clear();
        fieldWalk.push_back( className );
        for( std::size_t lvlBegin = 0; lvlBegin < fieldWalk.size(); )
        {
            const std::size_t lvlEnd = fieldWalk.size();
            if( !expandWalkLevel( lvlBegin, lvlEnd, fields.chaUp ) )
            {
                return nullptr;   // the cap left a base unvisited: this level may be incomplete, and deeper ones are unread
            }
            if( const auto [ hit, declaring ] = declaringBasesAt( lvlEnd, member, fields ); declaring != 0 )
            {
                return declaring == 1 ? hit : nullptr;   // two bases declaring it at one level → an ambiguous lookup
            }
            lvlBegin = lvlEnd;
        }
        return nullptr;
    }

    // One level of fieldEntryAt's walk: how many of fieldWalk[ lvlEnd, end ) declare member `name`, and the last one's typed entry.
    std::pair<const FlatRecvType*, std::size_t> declaringBasesAt( std::size_t lvlEnd, std::string_view name, const FieldRecvTables& fields ) const
    {
        const FlatRecvType* hit       = nullptr;
        std::size_t         declaring = 0;
        for( std::size_t i = lvlEnd; i < fieldWalk.size(); ++i )
        {
            if( const auto [ entry, declared ] = declaredFieldAt( fieldWalk[ i ], name, fields ); declared )
            {
                ++declaring;
                hit = entry;
            }
        }
        return { hit, declaring };
    }

    // Whether `className` declares a member `name`, and its typed "Class#field" entry when it has one (nullptr when the member's
    // type was not captured). Reuses keyBind.
    std::pair<const FlatRecvType*, bool> declaredFieldAt( std::string_view className, std::string_view name, const FieldRecvTables& fields ) const
    {
        keyBind.assign( className ).push_back( '#' );
        keyBind.append( name );
        if( const auto fit = fields.types.find( keyBind ); fit != fields.types.end() )
        {
            return { &fit->second, true };
        }
        return { nullptr, fields.declared.find( keyBind ) != fields.declared.end() };
    }

    // Append the direct bases of fieldWalk[ lvlBegin, lvlEnd ) that the walk has not visited. False when the kFieldWalkCap-name cap
    // left one out. Reuses keyScope.
    bool expandWalkLevel( std::size_t lvlBegin, std::size_t lvlEnd, const HashMap<std::string, std::vector<std::string>>& chaUp ) const
    {
        for( std::size_t i = lvlBegin; i < lvlEnd; ++i )
        {
            keyScope.assign( fieldWalk[ i ] );
            const auto uit = chaUp.find( keyScope );
            if( uit == chaUp.end() )
            {
                continue;
            }
            for( const std::string& base : uit->second )
            {
                if( std::find( fieldWalk.begin(), fieldWalk.end(), std::string_view( base ) ) != fieldWalk.end() )
                {
                    continue;
                }
                if( fieldWalk.size() >= kFieldWalkCap )
                {
                    return false;
                }
                fieldWalk.push_back( base );
            }
        }
        return true;
    }

    // prov="final-segment" (test/narrowcheck.sh arm 25): whether a named receiver's type at this site — the one Rule 2 narrows
    // on and CHA-lite prunes by — was written QUALIFIED. Such a narrow matched the type's final segment alone and never
    // checked its qualifier against the class's namespace (arm 24's wrong edge is exactly that), so the edge must not read
    // as uniquely resolved. `this`, a field, a bare call or an explicit `A::m()` answer false.
    bool finalSegmentTypeAt( const Reference& r ) const
    {
        if( r.recv != RecvKind::NamedVar || r.recvVar.empty() || !r.qualifier.empty() || r.fromSymbol == kNoNode )
        {
            return false;
        }
        const RecvVarType t = recvVarType( r );
        return t.writtenQualified && !t.name.empty();
    }

    RecvVarType recvVarType( const Reference& r ) const
    {
        // key built in the reused buffer (identical bytes to `std::to_string( r.fromSymbol ) + "#" + r.recvVar`)
        keyBind.clear();
        appendUint( keyBind, r.fromSymbol );
        keyBind.push_back( '#' );
        keyBind.append( r.recvVar );
        if( const auto sit = scopedDecls.byName.find( keyBind ); sit != scopedDecls.byName.end() )
        {
            return scopedRecvVarType( r, sit->second );
        }
        const FlatRecvType* const flat = flatRecvTypeOf( keyBind );
        if( flat == nullptr || ( flat->arrowOnly && !r.viaArrow ) )
        {
            return RecvVarType{};   // a smart pointer's pointee (a call result's, train 29) answers `->` only, never `.`
        }
        return RecvVarType{ flat->type, flat->writtenQualified, nullptr };
    }

    // recvVarType's lexical answer: the declaration of the name innermost at the site, and the type its record wrote
    RecvVarType scopedRecvVarType( const Reference& r, std::span<const ScopedRecvDecl> decls ) const
    {
        const ScopedRecvDecl* const innermost = innermostCoveringDecl( decls, r.startByte );
        if( innermost == nullptr || innermost->typeBinding >= kRecvDeclConflicted )
        {
            return RecvVarType{};   // no declaration in scope (a field or global of the name), a tie, or untyped/conflicted
        }
        const Binding& declared = ( *scopedDecls.bindings )[ innermost->typeBinding ];
        if( const WrittenPointeeText* const p = arrowPointeeOf( innermost->typeBinding ) )
        {
            // CPP-PTR-ALIAS: a smart pointer — `->` reaches the pointee, `.` the pointer's own members (no in-tree class)
            return r.viaArrow ? RecvVarType{ p->type, !p->qualified.empty(), &declared, p } : RecvVarType{};
        }
        if( declared.kind == LocalBindKind::ReturnType )   // a call result's class, resolved to the one in-tree class (graph.h)
        {
            return RecvVarType{ declared.typeName, false, &declared };
        }
        return namesStdType( declared.importedName ) ? RecvVarType{} : RecvVarType{ declared.typeName, !declared.importedName.empty(), &declared };
    }

    // CPP-PTR-ALIAS: the pointee a declaration record's smart-pointer type reaches through `->` (ScopedRecvDecls::arrowPointee)
    const WrittenPointeeText* arrowPointeeOf( std::uint32_t bindIndex ) const
    {
        if( scopedDecls.arrowPointee == nullptr )
        {
            return nullptr;
        }
        const auto p = scopedDecls.arrowPointee->find( bindIndex );
        return p == scopedDecls.arrowPointee->end() ? nullptr : &p->second;
    }

    // the qualifier the receiver's declaration wrote — the lexical record's own, else the flat table's kept one (read while
    // keyBind still holds this site's key) — and false when the flat table's records disagree: identity then stays out
    std::pair<bool, std::string_view> writtenQualifier( const RecvVarType& bound, const ClassIdentity& ids ) const
    {
        if( bound.pointee != nullptr )
        {
            return { true, std::string_view( bound.pointee->qualified ) };   // CPP-PTR-ALIAS: the pointee's own qualified text
        }
        if( bound.declared != nullptr )
        {
            // a call result's written qualifier (`ns::T`) was already resolved to its one class: no final-segment question left
            return { true, bound.declared->kind == LocalBindKind::ReturnType ? std::string_view{} : std::string_view( bound.declared->importedName ) };
        }
        const auto flat = ids.flatQualifier.find( keyBind );
        if( flat == ids.flatQualifier.end() )
        {
            return { true, std::string_view{} };
        }
        return { !flat->second.conflicting, flat->second.text };
    }

    // the innermost declaration whose span covers `siteByte`, or nullptr when none does or two declarations share
    // the innermost span (one scope cannot declare a name twice, so a tie is evidence we mis-read — refuse). Spans
    // inside one definition nest, so the innermost covering span is the one that starts LAST.
    static const ScopedRecvDecl* innermostCoveringDecl( std::span<const ScopedRecvDecl> decls, std::uint32_t siteByte ) noexcept
    {
        const ScopedRecvDecl* best = nullptr;
        bool                  tied = false;
        for( const ScopedRecvDecl& d : decls )
        {
            if( siteByte < d.spanStart || siteByte >= d.spanEnd )
            {
                continue;
            }
            if( best == nullptr || d.spanStart > best->spanStart || ( d.spanStart == best->spanStart && d.spanEnd < best->spanEnd ) )
            {
                best = &d;
                tied = false;
            }
            else if( d.spanStart == best->spanStart && d.spanEnd == best->spanEnd )
            {
                tied = true;
            }
        }
        return tied ? nullptr : best;
    }

    // Rule 3 — import/include-based FILE narrow. Given the bare-name candidate defs `cands` for a call inside
    // caller file `callerFileId`, keep the candidates that live in the ONE file the caller #includes / imports —
    // BUT ONLY when that is unambiguous. Writes the surviving ids into `out` and returns true iff it narrowed;
    // returns false (and leaves `out` untouched) ⇒ the caller falls through to the unchanged §2a ladder.
    //
    // Airtight "no wrong narrow" (the contract). Rule 3 fires ONLY when ALL hold:
    //   (1) the caller's file has ≥1 include/import edge (fileIncludes non-empty for callerFileId);
    //   (2) NO candidate lives in the caller's OWN file — a same-file def is the §2a same-file tier's job; letting
    //       Rule 3 override it could DROP the correct same-file target, so we bail and leave it to §2a;
    //   (3) EXACTLY ONE distinct INCLUDED file holds ≥1 candidate. 0 included files with a candidate → nothing to
    //       narrow to; ≥2 → the include set does NOT disambiguate (an honest split) → both bail to §2a.
    // When it fires, `out` holds exactly the candidates from that single included file — every one a real def the
    // bare ladder could also reach (a subset of `cands`); Rule 3 only PICKS the include-correct file's def earlier.
    // It can never invent a target, never empty a resolvable call, and never make a same-file call worse.
    //
    // Deterministic: `cands` is in symbol-id order (byName insertion order) and `fileIncludes`' row for callerFileId is a
    // sorted id set, so the "which single file" decision and the emitted `out` are a pure function of the inputs.
    //
    // `minCands` (default 2): the smallest set this rule reads. graph.h passes 1 for the set a call can reach BY NAME
    // after function-local defs were set aside (reachableByName) — there a lone survivor is not "already
    // unambiguous": the name is shared with the set-aside defs, and only import evidence may pick it.
    //
    // `includerDirOnly` (EXTQUAL-FIX1): read fileIncludes, the includer-directory closure, instead of rule3Includes. A MEMBER
    // call passes true: its Rule 3 tier is a hedge across every class of the chosen file, so a header only the include-root
    // probe reaches (Envoy envoy/server/filter_config.h, three factory classes) spread `factory->f()` over all three where main declined.
    bool rule3IncludeFile( const rw::SmallVec<NodeId, 2>& cands, std::uint32_t callerFileId,
                           std::vector<NodeId>& out, std::size_t minCands = 2, bool includerDirOnly = false ) const
    {
        const rw::FileSetStore& closure = includerDirOnly ? fileIncludes : rule3Includes;
        if( closure.empty( callerFileId ) )
        {
            return false; // no per-file include set, or the caller includes nothing → no narrow
        }
        if( cands.size() < minCands || cands.empty() )
        {
            return false; // already unambiguous → nothing for Rule 3 to do
        }

        // A candidate in the caller's OWN file short-circuits the whole rule.
        const auto includes = [ & ]( std::uint32_t f ) noexcept { return closure.contains( callerFileId, f ); };

        std::uint32_t chosenFile = 0xFFFFFFFFu;   // the single included file that holds candidate(s), or sentinel
        bool          multiFile  = false;         // ≥2 distinct included files hold candidates → ambiguous → bail
        for( NodeId c : cands )
        {
            if( c >= symFileId.size() )
            {
                continue;
            }
            const std::uint32_t cf = symFileId[ c ];
            if( cf == callerFileId )
            {
                return false; // (2) same-file candidate → leave to §2a
            }
            if( !includes( cf ) )
            {
                continue; // candidate not in an included file → ignore
            }
            if( chosenFile == 0xFFFFFFFFu )
            {
                chosenFile = cf; // first included file with a candidate
            }
            else if( cf != chosenFile )        { multiFile = true; }        // a SECOND distinct included file → ambiguous
        }
        if( multiFile || chosenFile == 0xFFFFFFFFu )
        {
            return false; // (3) 0 or ≥2 included files → degrade to §2a
        }

        // narrow: keep exactly the candidates from the one chosen included file (id order preserved from `cands`).
        out.clear();
        for( NodeId c : cands )
        {
            if( c < symFileId.size() && symFileId[c] == chosenFile )
            {
                out.push_back( c );
            }
        }
        return !out.empty();
    }
};

// Rule 3 asked once per (caller file, name's candidate list) instead of once per call. rule3IncludeFile is a pure
// function of (caller file, candidate list, minCands) and walks the WHOLE list with a membership test per candidate over
// the caller's transitive include set, so a file that calls one name N times paid that walk N times for one answer
// (C: thousands of include ids, a name defined in dozens of files). The key is the candidate list's own address — a
// byName entry, which buildGraph's resolve loop never inserts into or reorders — plus the file, held until the next
// reference of ANOTHER file replaces it (references arrive file by file, so one file's answers are all that is ever
// resident; out of order only costs a recompute, never a wrong answer). minCands is fixed at its default (2): the
// lists a call computes per reference (a reachableByName survivor set, a FalseEdgeRules-narrowed list) have no stable
// address and are never memoized. A hit hands back exactly the ids the first computation wrote, in the same order.
struct Rule3FileMemo
{
    struct Answer
    {
        std::uint32_t begin = 0;       // slice of `pool`
        std::uint32_t count = 0;
        bool          fired = false;   // rule3IncludeFile's return
    };
    std::uint32_t                                              fileId = kNoFile;   // the caller file the answers below are for
    HashMap<const rw::SmallVec<NodeId, 2>*, Answer>            answers;
    std::vector<NodeId>                                        pool;               // every fired answer's survivor ids, back to back

    // == narrower.rule3IncludeFile( cands, callerFileId, out ): true iff it narrowed (then `out` holds the survivors);
    // false leaves `out` untouched.
    // `includerDirOnly` is rule3IncludeFile's: one memo instance answers one closure (graph.h keeps one per closure)
    bool narrow( const Narrower& narrower, const rw::SmallVec<NodeId, 2>& cands, std::uint32_t callerFileId, std::vector<NodeId>& out, bool includerDirOnly = false )
    {
        if( callerFileId != fileId )
        {
            fileId = callerFileId;
            answers.clear();
            pool.clear();
        }
        const auto [ it, fresh ] = answers.try_emplace( &cands );
        Answer&    ans           = it->second;
        if( fresh )
        {
            ans.fired = narrower.rule3IncludeFile( cands, callerFileId, out, 2, includerDirOnly );
            if( ans.fired )
            {
                ans.begin = static_cast<std::uint32_t>( pool.size() );
                ans.count = static_cast<std::uint32_t>( out.size() );
                pool.insert( pool.end(), out.begin(), out.end() );
            }
            return ans.fired;
        }
        if( ans.fired )
        {
            out.assign( pool.begin() + ans.begin, pool.begin() + ans.begin + ans.count );
        }
        return ans.fired;
    }
};

// ── C++ template families: the canonical tier's fallback when a template-id qualifier keys no definition ──────────
// Ingest keys a primary template's out-of-line member by the bare template name and a specialization by its canonical
// template-id (ingest_names.h); a specialization header's base clause arrives as an inherit ref whose derived name is
// that template-id, so buildGraph's chaUp holds `Info<char>` → its bases too. What a call through `F<args>::name`
// can reach, when no definition is keyed `F<args>::name`, is decided here and nowhere else.

// Index one symbol into buildGraph's two canonical maps: a DEFINITION under "scope::name" (byScope) and, when its
// scope is a template-id, again under its template's family key (byFamily). Any symbol scoped by a template-id —
// a declaration too — also marks that specialization as EXISTING, under the scope text prefixed with '\x01' (a byte
// no scope or family key can hold): a call through an existing specialization that does not itself define the name
// must never fall back to its siblings.
// QUAL-NS-CALL-BIND: a C-family scope WRITTEN with `::` — the C++17 nested namespace `namespace rw::hashutil { … }`, an
// out-of-line nested class `struct Tree<T>::Leaf { … }` — is indexed under its LAST segment as well, because that is the
// one segment a call's qualifier keeps (ingest's H4 re-split): `hashutil::fnv1a64( s )`, `rw::hashutil::fnv1a64( s )` and
// `::rw::hashutil::fnv1a64( s )` all arrive with qualifier "hashutil", which the whole-scope key "rw::hashutil::fnv1a64"
// never matched — the call fell to the bare-name ladder and bound arch.h's same-named `rw::fnv1a64` (QUAL-NS-CALL-BIND
// Stage 0, test/qualnscallcheck.sh). The classic nesting `namespace rw { namespace hashutil { … } }` already scopes its
// members "hashutil", so both spellings of one namespace now key alike. Only the C family: another language's scope text
// is not a `::` path a qualifier re-splits.
inline void indexCanonicalScopeText( HashMap<std::string, rw::SmallVec<NodeId, 2>>& byScope, HashMap<std::string, rw::SmallVec<NodeId, 2>>& byFamily,
                                     std::string& key, std::string_view scope, const Symbol& s, bool definition )
{
    if( scope.back() == '>' )
    {
        key.assign( 1, '\x01' ).append( scope );
        byFamily[ key ];
    }
    if( !definition )
    {
        return;
    }
    key.clear();
    key.append( scope ).append( "::" ).append( s.name );
    byScope[ key ].push_back( s.id );
    if( appendTemplateFamilyKey( key, scope, s.name ) )
    {
        byFamily[ key ].push_back( s.id );
    }
}

inline void indexCanonicalScope( HashMap<std::string, rw::SmallVec<NodeId, 2>>& byScope, HashMap<std::string, rw::SmallVec<NodeId, 2>>& byFamily,
                                 std::string& key, const Symbol& s )
{
    if( s.scope.empty() )
    {
        return;
    }
    const bool definition = isDefinitionNotDeclaration( s );
    indexCanonicalScopeText( byScope, byFamily, key, s.scope, s, definition );
    const std::size_t sep = langFacts( s.lang ).transitiveIncludes ? namesplit::lastTopLevelScopeSep( s.scope ) : std::string_view::npos;
    if( sep != std::string_view::npos && sep + 2 < s.scope.size() )
    {
        indexCanonicalScopeText( byScope, byFamily, key, std::string_view( s.scope ).substr( sep + 2 ), s, definition );
    }
}

// The template-id class names chaUp holds — specializations with a base clause — byte-sorted, so the specializations
// of one template are one contiguous range (specializationsOf).
inline std::vector<std::string> sortedSpecializationNames( const HashMap<std::string, std::vector<std::string>>& chaUp )
{
    std::vector<std::string> names;
    for( const auto& [ derived, bases ] : chaUp )
    {
        if( !derived.empty() && derived.back() == '>' )
        {
            names.push_back( derived );
        }
    }
    std::sort( names.begin(), names.end() );
    return names;
}

// Everything the family fallback reads, owned by buildGraph.
struct CanonicalScopes
{
    const HashMap<std::string, rw::SmallVec<NodeId, 2>>&  byScope;
    const HashMap<std::string, rw::SmallVec<NodeId, 2>>&  byFamily;
    const std::vector<std::string>&                       specializationsWithBases;   // sortedSpecializationNames( chaUp )
    const Narrower&                                       narrower;                   // methodOnTypeOrBases — the CHA base walk
    const HashMap<std::string, std::vector<std::string>>& chaUp;
    const std::vector<Symbol>&                            symbols;                    // a candidate's scope, to widen it to its family
};

// Appends candidate ids to `cand` once each, past `before`, when `admit` accepts them.
template< class Admit >
struct CandidateSink
{
    std::vector<NodeId>& cand;
    std::size_t          before;
    Admit&               admit;

    void add( const rw::SmallVec<NodeId, 2>* ids )
    {
        for( std::size_t i = 0; ids != nullptr && i < ids->size(); ++i )
        {
            const NodeId c = ( *ids )[ i ];
            if( admit( c ) && std::find( cand.begin() + std::ptrdiff_t( before ), cand.end(), c ) == cand.end() )
            {
                cand.push_back( c );
            }
        }
    }
};

// The members of template `family` that supply `r.calleeName` beyond its primary: every specialization that defines it
// (byFamily) and every specialization with a base clause, through its own member or its bases.
template< class Admit >
inline void appendSpecializationMembers( CandidateSink<Admit>& sink, std::string& key, std::string_view family, const Reference& r,
                                         const CanonicalScopes& scopes )
{
    key.assign( family ).append( "::" ).append( r.calleeName );
    if( const auto it = scopes.byFamily.find( key ); it != scopes.byFamily.end() )
    {
        sink.add( &it->second );
    }
    key.assign( family ).push_back( '<' );
    const auto& specs = scopes.specializationsWithBases;
    for( auto it = rw::sortutil::lowerBound( specs.begin(), specs.end(), key ); it != specs.end() && it->starts_with( key ); ++it )
    {
        sink.add( scopes.narrower.methodOnTypeOrBases( *it, r, scopes.chaUp, /*skipSelf=*/false, /*unionOnMulti=*/true ) );
    }
}

// A member reached through a BASE may belong to a template family itself — `ImutContainerInfo<T>` inherits
// `ImutProfileInfo<T>::Profile`, and `ImutProfileInfo` has specializations — so each candidate a primary contributed is
// widened ONCE to its own template's specializations. The widening adds specialization members only, which a second
// pass would not widen again, so one pass is the fixpoint.
template< class Admit >
inline void widenToTemplateFamilies( CandidateSink<Admit>& sink, std::string& key, const Reference& r, const CanonicalScopes& scopes )
{
    const std::size_t assembled = sink.cand.size();
    for( std::size_t i = sink.before; i < assembled; ++i )
    {
        const std::string& scope = scopes.symbols[ sink.cand[ i ] ].scope;
        if( !scope.empty() && scope.back() != '>' )
        {
            appendSpecializationMembers( sink, key, scope, r, scopes );
        }
    }
}

// E#4's canonical tier: the defs keyed `qualifier::name` that `admit` (the caller's language/root filter) accepts,
// appended to `cand`. A C++ template-id qualifier that keys none is answered from its template's family, and only when
// the answer cannot be missing a body the call may reach:
//   * the written id names an EXISTING specialization (a member or a base clause says so) that does not define the
//     name → what that specialization inherits; if it inherits nothing, no answer;
//   * otherwise every specialization's own or inherited member joins what the PRIMARY supplies, itself or through its
//     bases. When the primary supplies nothing visible, the specializations alone answer only as a SPLIT of two or
//     more: a traits template whose primary defines no member (`DenseMapInfo<T>::getHashValue`) is answered by its
//     specializations, but a lone specialization beside a primary whose members are not visible — declared only, or
//     mis-scoped like llvm's `list_storage` — is no answer, because that primary may be the one the call reaches;
//   * either way a member reached through a base is widened to that base template's specializations.
// "No answer" leaves `cand` untouched, so the bare-name ladder decides exactly as it did before this fallback existed.
// More than one candidate is a split the caller discloses with amb=; a call through a template-id never lands on a
// same-named definition outside the template. `key` is the caller's reused buffer.
// `qualifier` is the call's written one, or the scope a declaration in force names for it (QUAL-NS-CALL-BIND: graph.h, from
// CallResultTypes::cppScopeNamedAt).
// Returns true when the answer is a template family's with its primary among the candidates (QUAL-NS-CALL-BIND F4): the
// caller keeps that split whole — the S6-C locality tie-break must not drop the primary, whose nested-class scope text
// (`Traits`) shares less with the caller than an out-of-line specialization's (`ThriftValue::Traits<bool>`) does.
template< class Admit >
inline bool appendCanonicalCandidates( std::vector<NodeId>& cand, std::string& key, std::string_view qualifier, const Reference& r, const CanonicalScopes& scopes,
                                       Admit&& admit )
{
    CandidateSink<Admit> sink { cand, cand.size(), admit };
    key.clear();
    key.append( qualifier ).append( "::" ).append( r.calleeName );
    if( const auto it = scopes.byScope.find( key ); it != scopes.byScope.end() )
    {
        sink.add( &it->second );
    }
    if( cand.size() != sink.before || !appendTemplateFamilyKey( key, qualifier, r.calleeName ) )
    {
        return false;
    }
    key.assign( 1, '\x01' ).append( qualifier );
    bool existingSpecialization = scopes.byFamily.find( key ) != scopes.byFamily.end();
    key.assign( qualifier );   // chaUp is not a transparent map: the reused buffer, not a per-call std::string
    existingSpecialization = existingSpecialization || scopes.chaUp.find( key ) != scopes.chaUp.end();
    const std::string_view family = existingSpecialization ? qualifier : namesplit::stripTemplateArgs( qualifier );
    sink.add( scopes.narrower.methodOnTypeOrBases( family, r, scopes.chaUp, /*skipSelf=*/existingSpecialization, /*unionOnMulti=*/true ) );
    const bool primarySupplies = cand.size() != sink.before;
    if( existingSpecialization && !primarySupplies )
    {
        return false;
    }
    if( !existingSpecialization )
    {
        appendSpecializationMembers( sink, key, family, r, scopes );
    }
    if( !primarySupplies && cand.size() < sink.before + 2 )
    {
        cand.resize( sink.before );   // a lone specialization with no visible primary member is no answer (see above)
        return false;
    }
    widenToTemplateFamilies( sink, key, r, scopes );
    return primarySupplies && cand.size() > sink.before + 1;
}

}   // namespace rw
