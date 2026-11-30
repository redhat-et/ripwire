#pragma once
// looplang_cpp.h — the super-linear kind's C++ and C table (GENERIC-LOOP-FACTS §6.1). Data only: the engine is loopfacts.h.
// A row says what an operation costs on which receiver class; an operation no row names costs O(1) (absence means One),
// and a receiver the function does not type matches no class-conditioned row (no row is printed for it).

#include <array>
#include <string_view>

#include "loopfacts.h"

namespace rw::loopfacts::cpp
{

using enum OpForm;
using enum OpOrder;
using enum OpCls;
using enum Operand;
using enum ArgCond;

inline constexpr ClsMask kSeqStr = bit( Cls::Seq ) | bit( Cls::Str );
inline constexpr ClsMask kSeq    = bit( Cls::Seq );
inline constexpr ClsMask kStr    = bit( Cls::Str );
inline constexpr ClsMask kTree   = bit( Cls::Tree );
inline constexpr ClsMask kHash   = bit( Cls::Hash );

inline constexpr std::array<HeadRow, 4> kHeads = { { { "for", HeadShape::CFor }, { "for", HeadShape::RangeColon }, { "while", HeadShape::While }, { "do", HeadShape::DoWhile } } };

// Standard algorithms that take a callable: the lambda is a loop body over the driver (argument 0, or its iterator pair).
inline constexpr std::array<CallbackRow, 18> kCallbacks = { {
    { "std::for_each" },   { "ranges::for_each" }, { "std::transform" },    { "std::copy_if" },   { "ranges::copy_if" },  { "std::find_if" },
    { "std::find_if_not" }, { "std::any_of" },      { "std::all_of" },       { "std::none_of" },   { "std::count_if" },    { "std::remove_if" },
    { "std::erase_if" },    { "std::partition" },   { "std::stable_partition" }, { "ranges::find_if" }, { "ranges::any_of" }, { "ranges::all_of" },
} };
inline constexpr std::array<std::string_view, 2> kLinks = { "begin", "end" };

inline constexpr std::array<TypeRow, 22> kTypes = { {
    { "vector", TypeForm::TypeName, Cls::Seq },          { "span", TypeForm::TypeName, Cls::Seq },          { "array", TypeForm::TypeName, Cls::Seq },
    { "deque", TypeForm::TypeName, Cls::Deque },         { "initializer_list", TypeForm::TypeName, Cls::Seq }, { "svector", TypeForm::TypeName, Cls::Seq },
    { "string", TypeForm::TypeName, Cls::Str },          { "string_view", TypeForm::TypeName, Cls::Str },   { "wstring", TypeForm::TypeName, Cls::Str },
    { "u8string", TypeForm::TypeName, Cls::Str },        { "unordered_map", TypeForm::TypeName, Cls::Hash }, { "unordered_set", TypeForm::TypeName, Cls::Hash },
    { "unordered_multimap", TypeForm::TypeName, Cls::Hash }, { "HashMap", TypeForm::TypeName, Cls::Hash },  { "HashSet", TypeForm::TypeName, Cls::Hash },
    { "dynamic_map", TypeForm::TypeName, Cls::Hash },    { "map", TypeForm::TypeName, Cls::Tree },          { "set", TypeForm::TypeName, Cls::Tree },
    { "multimap", TypeForm::TypeName, Cls::Tree },       { "btree_map", TypeForm::TypeName, Cls::Tree },    { "btree_set", TypeForm::TypeName, Cls::Tree },
    { "shared_ptr", TypeForm::TypeName, Cls::Shared },
} };

// The 86 cost rows of §6.1 (grouped as the design lists them), plus the std::distance decline row §6.1 lists uncounted.
inline constexpr std::array<CostRow, 87> kCosts = { {
    // Search, any receiver, operand argument 0 / its iterator pair (26)
    { "std::find", Free, kAnyCls, N, Search, IterPairRoot },        { "std::find_if", Free, kAnyCls, N, Search, IterPairRoot },
    { "std::find_if_not", Free, kAnyCls, N, Search, IterPairRoot }, { "std::find_first_of", Free, kAnyCls, N, Search, IterPairRoot },
    { "std::adjacent_find", Free, kAnyCls, N, Search, IterPairRoot }, { "std::search", Free, kAnyCls, N, Search, IterPairRoot },
    { "std::find_end", Free, kAnyCls, N, Search, IterPairRoot },    { "std::equal", Free, kAnyCls, N, Search, IterPairRoot },
    { "std::mismatch", Free, kAnyCls, N, Search, IterPairRoot },    { "std::any_of", Free, kAnyCls, N, Search, IterPairRoot },
    { "std::all_of", Free, kAnyCls, N, Search, IterPairRoot },      { "std::none_of", Free, kAnyCls, N, Search, IterPairRoot },
    { "std::min_element", Free, kAnyCls, N, Search, IterPairRoot }, { "std::max_element", Free, kAnyCls, N, Search, IterPairRoot },
    { "std::minmax_element", Free, kAnyCls, N, Search, IterPairRoot }, { "std::accumulate", Free, kAnyCls, N, Search, IterPairRoot },
    { "std::reduce", Free, kAnyCls, N, Search, IterPairRoot },      { "ranges::find", Free, kAnyCls, N, Search, Arg0 },
    { "ranges::find_if", Free, kAnyCls, N, Search, Arg0 },          { "ranges::contains", Free, kAnyCls, N, Search, Arg0 },
    { "ranges::any_of", Free, kAnyCls, N, Search, Arg0 },           { "ranges::all_of", Free, kAnyCls, N, Search, Arg0 },
    { "ranges::none_of", Free, kAnyCls, N, Search, Arg0 },          { "ranges::search", Free, kAnyCls, N, Search, Arg0 },
    { "ranges::equal", Free, kAnyCls, N, Search, Arg0 },            { "ranges::min_element", Free, kAnyCls, N, Search, Arg0 },
    { "ranges::max_element", Free, kAnyCls, N, Search, Arg0 },
    // Count (5, and the distance decline)
    { "std::count", Free, kAnyCls, N, Count, IterPairRoot },        { "std::count_if", Free, kAnyCls, N, Count, IterPairRoot },
    { "ranges::count", Free, kAnyCls, N, Count, Arg0 },             { "ranges::count_if", Free, kAnyCls, N, Count, Arg0 },
    { "std::distance", Free, kAnyCls, One, Count, IterPairRoot },   // declines: random-access ranges are O(1); a tree's is not typed here
    // Search, method, on a sequence or a string (7)
    { "find", Method, kSeqStr, N, Search, Receiver, StartCarried },  { "rfind", Method, kSeqStr, N, Search, Receiver, StartCarried },
    { "find_first_of", Method, kSeqStr, N, Search, Receiver, StartCarried }, { "find_last_of", Method, kSeqStr, N, Search, Receiver, StartCarried },
    { "find_first_not_of", Method, kSeqStr, N, Search, Receiver, StartCarried }, { "find_last_not_of", Method, kSeqStr, N, Search, Receiver, StartCarried },
    { "contains", Method, kSeqStr, N, Search, Receiver },
    // Lookup on a tree, log N counted 0 (11)
    { "find", Method, kTree, Log, Lookup, Receiver },               { "count", Method, kTree, Log, Lookup, Receiver },
    { "contains", Method, kTree, Log, Lookup, Receiver },           { "at", Method, kTree, Log, Lookup, Receiver },
    { "lower_bound", Method, kTree, Log, Lookup, Receiver },        { "upper_bound", Method, kTree, Log, Lookup, Receiver },
    { "equal_range", Method, kTree, Log, Lookup, Receiver },        { "std::lower_bound", Free, kAnyCls, Log, Lookup, IterPairRoot },
    { "std::upper_bound", Free, kAnyCls, Log, Lookup, IterPairRoot }, { "std::binary_search", Free, kAnyCls, Log, Lookup, IterPairRoot },
    { "std::equal_range", Free, kAnyCls, Log, Lookup, IterPairRoot },
    // Lookup on a hash, O(1) (4)
    { "find", Method, kHash, One, Lookup, Receiver },               { "count", Method, kHash, One, Lookup, Receiver },
    { "contains", Method, kHash, One, Lookup, Receiver },           { "at", Method, kHash, One, Lookup, Receiver },
    // Front / middle erase (4)
    { "erase", Method, kSeqStr, N, FrontErase, Receiver, Arg0Begin }, { "erase", Method, kStr, N, FrontErase, Receiver, Arg0Zero },
    { "pop_front", Method, kSeq, N, FrontErase, Receiver },         { "erase", Method, kSeq, One, MidErase, Receiver },   // any other position: not read in stage 1
    // Front insert (3)
    { "insert", Method, kSeqStr, N, FrontInsert, Receiver, Arg0Begin }, { "insert", Method, kStr, N, FrontInsert, Receiver, Arg0Zero },
    { "emplace", Method, kSeq, N, FrontInsert, Receiver, Arg0Begin },
    // Rebuild (3): `s = s + x` and `s = x + s` are read by the engine's self-rebuild mode; `s = s.substr( n )` too
    { "operator+", Rebuild, kStr, N, SelfRebuild, Receiver },        { "substr", Rebuild, kStr, N, SelfRebuild, Receiver },
    { "concat", Rebuild, kSeqStr, One, SelfRebuild, Receiver },      // a project's own concat is not a row (stage 2 reads its body)
    // Growing copy (2)
    { "assign", Method, kSeqStr, N, GrowingCopy, Receiver },         { "operator=", Rebuild, kSeqStr | kHash | kTree, One, GrowingCopy, Rhs },   // copy-assign: not read in stage 1
    // Sort, N log N (5)
    { "std::sort", Free, kAnyCls, NLogN, Sort, IterPairRoot },       { "std::stable_sort", Free, kAnyCls, NLogN, Sort, IterPairRoot },
    { "ranges::sort", Free, kAnyCls, NLogN, Sort, Arg0 },            { "ranges::stable_sort", Free, kAnyCls, NLogN, Sort, Arg0 },
    { "sort", Method, kSeq, NLogN, Sort, Receiver },
    // Whole pass (8)
    { "std::remove", Free, kAnyCls, N, WholePass, IterPairRoot },    { "std::remove_if", Free, kAnyCls, N, WholePass, IterPairRoot },
    { "std::erase", Free, kAnyCls, N, WholePass, Arg0 },             { "std::erase_if", Free, kAnyCls, N, WholePass, Arg0 },
    { "std::unique", Free, kAnyCls, N, WholePass, IterPairRoot },    { "std::reverse", Free, kAnyCls, N, WholePass, IterPairRoot },
    { "std::fill", Free, kAnyCls, N, WholePass, IterPairRoot },      { "std::rotate", Free, kAnyCls, N, WholePass, IterPairRoot },
    // C (8)
    { "strlen", Free, kAnyCls, N, WholePass, Arg0 },                 { "strchr", Free, kAnyCls, N, Search, Arg0 },
    { "strrchr", Free, kAnyCls, N, Search, Arg0 },                   { "strstr", Free, kAnyCls, N, Search, Arg0 },
    { "memchr", Free, kAnyCls, N, Search, Arg0 },                    { "strcat", Free, kAnyCls, N, SelfRebuild, Arg0 },
    { "strcspn", Free, kAnyCls, N, Search, Arg0 },                   { "strspn", Free, kAnyCls, N, Search, Arg0 },
} };

inline constexpr std::array<std::string_view, 12> kAppenders = { "push_back", "emplace_back", "insert", "append", "emplace", "push",
                                                                 "push_front", "emplace_front", "emplace_hint", "try_emplace", "insert_or_assign", "add" };
inline constexpr std::array<std::string_view, 10> kMutators = { "clear", "erase", "pop_back", "pop_front", "resize", "assign", "swap", "reset", "sort", "shrink_to_fit" };
inline constexpr std::array<CapRow, 4> kCaps = { { { "substr", 1 }, { "first", 0 }, { "take", 0 }, { "subspan", 1 } } };
inline constexpr std::array<std::string_view, 2> kSeparators = { ".", "->" };
inline constexpr std::array<std::string_view, 3> kNeedles = { "for", "while", "_of" };

inline constexpr LoopLang kCpp{
    .lang = Lang::Cpp, .alsoLang = Lang::C, .status = Status::ReportOnly, .lex = LexMode::Cpp, .lexFacts = { .lineComment = "//" },
    .blocks = Blocks::Brace, .heads = kHeads, .callbacks = kCallbacks, .links = kLinks, .lambda = LambdaForm::CppCapture,
    .comp = CompForm::None, .paths = { .separators = kSeparators, .selfWord = "this", .memberPrefix = "m_", .memberSuffix = true },
    .decl = DeclForm::TypeFirst, .types = kTypes, .costs = kCosts, .appenders = kAppenders, .mutators = kMutators, .caps = kCaps,
    .needles = kNeedles, .revision = 1,
};

}   // namespace rw::loopfacts::cpp
