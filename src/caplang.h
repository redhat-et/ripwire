#pragma once

// caplang.h — the per-language data of CAP-DECAY (design of record tmp/orch-1129/cap-decay/DESIGN.md §2.4, lane CD-1a).
//
// One constexpr CapLang row per language, the LoopLang pattern: what a constant looks like, which calls clamp (form B) or
// cut (form D) a collection, which wrappers keep a link (alias / view / copy / move), which calls reduce a collection to a
// scalar (the link is lost on purpose), which calls scan a collection for membership (the D7 half that reads) and which grow
// one (the half that writes), external-input producers and output sinks. The token reader that applies a row is code, not
// data: C/C++ has one (capdecay_cpp.h, on the reach module's tokens). Python, TypeScript and Rust have no reader yet
// (reach_cpp.h stays C/C++-only through stage 1), so their rows ship as data with status Off and turn on with the generic
// reader. Nothing here prints, and nothing reads these rows unless RW_CAPDECAY_DUMP is set.

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace rw::capdecay
{

// Owner question 1 (DESIGN §6, §11) is open: a named signal of the 14th kind (recommended) or its own 15th kind. CD-1a is
// dump-only, so the spelling lives here, once; CD-1b reads these two constants for the row's kind= and signal=.
inline constexpr std::string_view kKindName   = "super-linear";
inline constexpr std::string_view kSignalName = "cap-decay";

// Where a language's reader stands. Only DumpOnly (and later ReportOnly / On) is read; Off rows are data for the generic
// reader and for the fixture sets (test/capdecayfixtures/{py,ts,rs}).
enum class CapLangStatus : std::uint8_t
{
    Off,
    DumpOnly,
    ReportOnly,
    On,
};
inline constexpr std::array<std::string_view, 4> kCapLangStatusNames = { "off", "dump", "report", "on" };

// What a compile-time constant looks like in the language (the cap's K). A literal number is never a cap (M5 shape 5).
enum class ConstRule : std::uint8_t
{
    KPrefixOrUpper,     // C/C++: kName, or ALL_CAPS (the house rule silentcap.h states)
    UpperSnake,         // Python: UPPER_SNAKE at module or class scope
    UpperSnakeOrConst,  // TS/JS: UPPER_SNAKE, or a module-scope const number
    ConstStaticUpper,   // Rust: const / static UPPER_SNAKE
};

struct CapLang
{
    std::string_view                  name;
    CapLangStatus                     status;
    ConstRule                         constRule;
    std::span<const std::string_view> clampCalls;      // form B: the clamp's callee, with X.size() and K as its two arguments
    std::span<const std::string_view> sizeCalls;       // the size reads a clamp or a size guard names (X.size(), len( X ))
    std::span<const std::string_view> cutCalls;        // form D: a member cut whose last argument is K
    std::span<const std::string_view> viewCalls;       // wrappers that keep the link exactly (alias / view)
    std::span<const std::string_view> copyCalls;       // wrappers that keep the link at the same size (copy / move)
    std::span<const std::string_view> reducerCalls;    // member calls that make a scalar: the link is lost on purpose
    std::span<const std::string_view> scanCalls;       // membership scans over a sequence (D7's read)
    std::span<const std::string_view> growCalls;       // member calls that append to their receiver (D7's write, a fill link)
    std::span<const std::string_view> externalInputs;  // producers whose result is external input (a Producer root; data only: no reader reads it in CD-1a)
    std::span<const std::string_view> sinks;           // output sinks: a capped result that only feeds these is a display cap
};

namespace lang_rows
{
// C/C++ (the one reader in CD-1a).
inline constexpr std::array<std::string_view, 2> kCppClamp    = { "min", "clamp" };
inline constexpr std::array<std::string_view, 3> kCppSize     = { "size", "length", "ssize" };
inline constexpr std::array<std::string_view, 4> kCppCut      = { "substr", "first", "take", "resize" };
inline constexpr std::array<std::string_view, 5> kCppView     = { "span", "string_view", "as_const", "cref", "ref" };
inline constexpr std::array<std::string_view, 3> kCppCopy     = { "move", "forward", "string" };
inline constexpr std::array<std::string_view, 12> kCppReducer = { "size", "length", "empty", "front", "back", "find", "count", "contains", "at",
                                                                  "data", "rfind", "compare" };
inline constexpr std::array<std::string_view, 5> kCppScan     = { "find", "find_if", "any_of", "none_of", "all_of" };
inline constexpr std::array<std::string_view, 7> kCppGrow     = { "push_back", "emplace_back", "push_front", "emplace_front", "insert", "append",
                                                                  "emplace" };
inline constexpr std::array<std::string_view, 6> kCppExternal = { "argv", "getenv", "getline", "fread", "ifstream", "read" };
inline constexpr std::array<std::string_view, 5> kCppSink     = { "print", "println", "format", "emitTo", "fwrite" };

// Python (status Off: no reader yet).
inline constexpr std::array<std::string_view, 1> kPyClamp    = { "min" };
inline constexpr std::array<std::string_view, 1> kPySize     = { "len" };
inline constexpr std::array<std::string_view, 2> kPyCut      = { "islice", "[:K]" };
inline constexpr std::array<std::string_view, 1> kPyView     = { "=" };
inline constexpr std::array<std::string_view, 3> kPyCopy     = { "list", "copy", "[:]" };
inline constexpr std::array<std::string_view, 5> kPyReducer  = { "len", "[0]", "in", "any", "sum" };
inline constexpr std::array<std::string_view, 2> kPyScan     = { "in", "index" };
inline constexpr std::array<std::string_view, 3> kPyGrow     = { "append", "extend", "insert" };
inline constexpr std::array<std::string_view, 4> kPyExternal = { "sys.argv", "open", "input", "json.load" };
inline constexpr std::array<std::string_view, 3> kPySink     = { "print", "write", "logging" };

// TypeScript / JavaScript (status Off).
inline constexpr std::array<std::string_view, 1> kTsClamp    = { "Math.min" };
inline constexpr std::array<std::string_view, 1> kTsSize     = { "length" };
inline constexpr std::array<std::string_view, 2> kTsCut      = { "slice", "splice" };
inline constexpr std::array<std::string_view, 1> kTsView     = { "=" };
inline constexpr std::array<std::string_view, 3> kTsCopy     = { "...", "Array.from", "slice" };
inline constexpr std::array<std::string_view, 4> kTsReducer  = { "length", "includes", "find", "some" };
inline constexpr std::array<std::string_view, 4> kTsScan     = { "includes", "indexOf", "find", "some" };
inline constexpr std::array<std::string_view, 3> kTsGrow     = { "push", "unshift", "splice" };
inline constexpr std::array<std::string_view, 4> kTsExternal = { "process.argv", "readFileSync", "req.body", "JSON.parse" };
inline constexpr std::array<std::string_view, 3> kTsSink     = { "console", "res.send", "write" };

// Rust (status Off).
inline constexpr std::array<std::string_view, 2> kRsClamp    = { "min", "cmp::min" };
inline constexpr std::array<std::string_view, 1> kRsSize     = { "len" };
inline constexpr std::array<std::string_view, 3> kRsCut      = { "truncate", "take", "[..K]" };
inline constexpr std::array<std::string_view, 4> kRsView     = { "&", "as_slice", "as_str", "iter" };
inline constexpr std::array<std::string_view, 3> kRsCopy     = { "clone", "to_vec", "to_owned" };
inline constexpr std::array<std::string_view, 4> kRsReducer  = { "len", "first", "contains", "any" };
inline constexpr std::array<std::string_view, 3> kRsScan     = { "contains", "iter().any", "iter().position" };
inline constexpr std::array<std::string_view, 3> kRsGrow     = { "push", "extend", "insert" };
inline constexpr std::array<std::string_view, 3> kRsExternal = { "env::args", "fs::read_to_string", "stdin" };
inline constexpr std::array<std::string_view, 3> kRsSink     = { "println!", "write!", "format!" };
}   // namespace lang_rows

enum class CapLangId : std::uint8_t
{
    Cpp,
    Python,
    TypeScript,
    Rust,
};
inline constexpr std::size_t kCapLangCount = 4;

// The registry, indexed by CapLangId.
inline constexpr std::array<CapLang, kCapLangCount> kCapLangs = { {
    { "cpp", CapLangStatus::DumpOnly, ConstRule::KPrefixOrUpper, lang_rows::kCppClamp, lang_rows::kCppSize, lang_rows::kCppCut, lang_rows::kCppView,
      lang_rows::kCppCopy, lang_rows::kCppReducer, lang_rows::kCppScan, lang_rows::kCppGrow, lang_rows::kCppExternal, lang_rows::kCppSink },
    { "py", CapLangStatus::Off, ConstRule::UpperSnake, lang_rows::kPyClamp, lang_rows::kPySize, lang_rows::kPyCut, lang_rows::kPyView,
      lang_rows::kPyCopy, lang_rows::kPyReducer, lang_rows::kPyScan, lang_rows::kPyGrow, lang_rows::kPyExternal, lang_rows::kPySink },
    { "ts", CapLangStatus::Off, ConstRule::UpperSnakeOrConst, lang_rows::kTsClamp, lang_rows::kTsSize, lang_rows::kTsCut, lang_rows::kTsView,
      lang_rows::kTsCopy, lang_rows::kTsReducer, lang_rows::kTsScan, lang_rows::kTsGrow, lang_rows::kTsExternal, lang_rows::kTsSink },
    { "rs", CapLangStatus::Off, ConstRule::ConstStaticUpper, lang_rows::kRsClamp, lang_rows::kRsSize, lang_rows::kRsCut, lang_rows::kRsView,
      lang_rows::kRsCopy, lang_rows::kRsReducer, lang_rows::kRsScan, lang_rows::kRsGrow, lang_rows::kRsExternal, lang_rows::kRsSink },
} };

inline constexpr const CapLang& capLang( CapLangId id ) noexcept
{
    return kCapLangs[ std::size_t( id ) ];
}

// The row order is the enum order: a row out of place would hand one language another's tables.
static_assert( kCapLangs[ std::size_t( CapLangId::Cpp ) ].name == "cpp" && kCapLangs[ std::size_t( CapLangId::Python ) ].name == "py"
               && kCapLangs[ std::size_t( CapLangId::TypeScript ) ].name == "ts" && kCapLangs[ std::size_t( CapLangId::Rust ) ].name == "rs" );

// A cap's constant by the language's rule. KPrefixOrUpper: `k` then a capital (kMaxUniqueQueryTerms), or an identifier of
// capitals, digits and underscores holding at least two capitals (MAX_TERMS). The other rules share the UPPER test; their
// scope half (module, class, const / static) is the generic reader's to check.
inline constexpr bool isConstName( std::string_view w, ConstRule rule ) noexcept
{
    if( w.empty() )
    {
        return false;
    }
    if( rule == ConstRule::KPrefixOrUpper && w.size() > 1 && w[0] == 'k' && w[1] >= 'A' && w[1] <= 'Z' )
    {
        return true;
    }
    std::size_t capitals = 0;
    for( const char c : w )
    {
        const bool upper = c >= 'A' && c <= 'Z';
        if( !upper && !( c >= '0' && c <= '9' ) && c != '_' )
        {
            return false;
        }
        capitals += upper ? 1u : 0u;
    }
    return capitals >= 2 && !( w[0] >= '0' && w[0] <= '9' );
}

static_assert( isConstName( "kMaxUniqueQueryTerms", ConstRule::KPrefixOrUpper ) && isConstName( "MAX_TERMS", ConstRule::UpperSnake )
               && !isConstName( "k", ConstRule::KPrefixOrUpper ) && !isConstName( "keys", ConstRule::KPrefixOrUpper )
               && !isConstName( "N", ConstRule::KPrefixOrUpper ) && !isConstName( "kmax", ConstRule::KPrefixOrUpper )
               && !isConstName( "kAlias", ConstRule::UpperSnake ) );

}   // namespace rw::capdecay
