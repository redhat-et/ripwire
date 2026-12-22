#pragma once

// lang.h — which languages exist: the `Lang` enum and its count. The leaf of the language layer (issue #892, option C):
//
//     lang.h (which languages exist)  <-  langfacts.h (facts about each language)  <-  model.h (the data model, which reads facts)
//                                                                                          <-  everything else
//
// It includes nothing of the project but infra/enumcount.h, so langfacts.h can name a `Lang` without including model.h, and model.h can
// read langfacts.h's columns. The include direction is held by test/langidentitycheck.sh ("include direction" arm): a langfacts.h
// that includes model.h again fails the gate. `Lang` values are on-disk cache keys: append only, never move an enumerator.

#include "infra/enumcount.h"   // rw::enumCountIsExact — the compile-time proof beside kLangCount

#include <cstddef>
#include <cstdint>

namespace rw
{

// NOTE: Json sits AFTER Unknown deliberately. serialize.h pins `static_assert( int(Lang::Unknown)==12 )`
// and sizes contentBytesByLang[13] on it (clamping any lang index >= 13 into the Unknown token-calib
// bucket — its own designed headroom). Keeping Unknown at 12 lets JSON (a pure-data language with no
// call graph) land at 13 without disturbing that file. Json is lang-incompatible with everything but
// itself via langCompatible (graph.h) and emits ZERO references, so it never forms cross-language edges.
// CSharp is appended AFTER Json for the SAME reason (B6.2): it reuses Json's headroom — index 14 also
// clamps into the Unknown bucket in serialize.h's contentBytesByLang[13] loop (harmless, additive,
// zero renumbering of any existing Lang value) — while `bytesPerTokenFor` (a linear scan, not an
// array index) still picks up its own kTokenCalib entry everywhere else. C is appended AFTER CSharp
// (L3) for the SAME reason again: index 15 clamps into the identical Unknown-bucket headroom, zero
// renumbering of Cpp..CSharp. `.h` stays C++-owned (ingest.cpp's kLangTable) — a C header parses
// acceptably under the C++ grammar and ownership of `.h` between C/C++/ObjC is inherently ambiguous
// without a project-config signal this tool doesn't have; graph.h's langCompatible bridges Cpp<->C
// (like the existing Cpp<->ObjC bridge) so a .c definition still resolves against its .h declaration.
// Toml is appended AFTER C for the SAME reason a FOURTH time: index 16 clamps into the identical
// Unknown-bucket headroom in serialize.h, zero renumbering of Cpp..C. Like Json it is a pure-data
// language — lang-incompatible with everything but itself, zero references, zero call edges.
// Yaml is appended AFTER Toml for the SAME reason a FIFTH time: index 17 clamps into the identical
// Unknown-bucket headroom in serialize.h, zero renumbering of Cpp..Toml. The third pure-data lane.
// Php (18) and Lua (19) are appended AFTER Yaml for the SAME reason a SIXTH and SEVENTH time: both
// clamp into the identical Unknown-bucket headroom in serialize.h, zero renumbering of Cpp..Yaml.
// UNLIKE Json/Toml/Yaml these two are CODE languages with real call graphs — they are simply the next
// two free indexes, and APPENDING (never inserting) is what keeps every on-disk cache key stable.
// Dart (21) is appended AFTER Elixir for the SAME reason an EIGHTH time (test/dartcheck.sh).
// Kotlin (22) is appended AFTER Dart for a NINTH time: it clamps into the identical Unknown-bucket
// headroom in serialize.h, zero renumbering of Cpp..Dart. A CODE language with a real call graph,
// JVM-bridged to Java via graph.h's langCompatible (mirroring the existing Cpp<->ObjC and Cpp<->C
// bridges) so a mixed Kotlin+Java module (the Android norm) resolves calls across the language
// boundary instead of dropping every one of them as unresolved.
// Proto (25, PROTO-INDEX) is appended AFTER Clojure: a Protocol Buffers schema is an interface definition, not code
// (isCodeLang false): message / enum / service / rpc / enum value definitions, no call sites, lang-incompatible with
// every language, so a generated Rust or Go name never binds to it as a proven edge (forreexport.h's gen rung links
// it by name, hedged).
// Smali (26) is appended AFTER Proto: Dalvik bytecode, a code language, not lang-compatible with Java or Kotlin.
// Zig (27) is appended AFTER Smali: systems language, a code language, file-edge unmeasured until STEP 5.
// SystemVerilog (28) is appended AFTER Zig ONLY in a build configured with -DRIPWIRE_GRAMMAR_SYSTEMVERILOG=ON (the
// RIPWIRE_HAVE_SYSTEMVERILOG define): its grammar is optional, and a default build has no such enumerator at all, so
// kLangCount, every per-language table and every byte a default build prints stay exactly what they were. kLastLang
// names the last enumerator of THIS build; per-language tables add their SystemVerilog row under the same define.
#ifdef RIPWIRE_HAVE_SYSTEMVERILOG
enum class Lang : std::uint8_t { Cpp, Python, TypeScript, Go, Rust, Swift, ObjC, Markdown, JavaScript, Bash, Java, Ruby, Unknown, Json, CSharp, C, Toml, Yaml, Php, Lua, Elixir, Dart, Kotlin, GDScript, Clojure, Proto, Smali, Zig, SystemVerilog };
inline constexpr Lang kLastLang = Lang::SystemVerilog;
// The optional grammars this build compiled in, as --version and --doctor print them (both "" in a default build, which prints
// nothing extra: its output is byte-identical to a build without the option).
inline constexpr const char* kOptionalGrammarsVersionToken = ", grammars+=systemverilog";
inline constexpr const char* kOptionalGrammarsDoctorAttr   = " optional=\"systemverilog\"";
#else
enum class Lang : std::uint8_t { Cpp, Python, TypeScript, Go, Rust, Swift, ObjC, Markdown, JavaScript, Bash, Java, Ruby, Unknown, Json, CSharp, C, Toml, Yaml, Php, Lua, Elixir, Dart, Kotlin, GDScript, Clojure, Proto, Smali, Zig };
inline constexpr Lang kLastLang = Lang::Zig;
inline constexpr const char* kOptionalGrammarsVersionToken = "";
inline constexpr const char* kOptionalGrammarsDoctorAttr   = "";
#endif
// The number of Lang enumerators. MUST stay ( last enumerator + 1 ): any per-language array sized by
// a LITERAL silently drops the tail when a language is appended, and the drop is invisible because
// the affected code paths just see a zero. That happened: nonlocalstate.h's filesByLang was a
// hardcoded 16 while Php(18), Lua(19) and Elixir(20) existed, so --nonlocal-state never disclosed
// those three as unanalyzed even though kUnanalyzedLangs listed Php and Lua. Size per-language
// arrays with this, never with a number.
inline constexpr std::size_t kLangCount = static_cast<std::size_t>( kLastLang ) + 1;
// ...and the cache readers validate every cached Lang byte against it, so a stale kLangCount would also refuse
// the new language's records. The compile-time proof (infra/enumcount.h) makes the append a build error instead.
static_assert( enumCountIsExact<Lang, kLangCount>(), "kLangCount must name the LAST Lang enumerator — move it with the append" );

} // namespace rw
