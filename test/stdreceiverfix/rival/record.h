// (R) CodeRabbit on PR #1145: a std-template member's proof stands only when every declaration of its key ("Class#field", the
// bare class name) is that std type. Two declarations the field tables never read compete with it:
//   (R1) an ARRAY member of an in-tree type in a same-named class (`FxNotedModel events[ 4 ];`, no compose record of its own)
//   (R2) a member declared in the other branch of `#if … #else … #endif` as an in-tree type
// Each call keeps main's answer: FxNotedModel::store by name. (R3) two std branches of one member still prove it std.
#pragma once
#include "model.h"
#include <atomic>
#include <cstdint>

struct FxArr
{
    std::atomic<uint64_t> events[ 4 ] {};
    void stdSide() { events[ 0 ].store( 1 ); }
};
namespace other
{
struct FxArr
{
    FxNotedModel events[ 4 ];
    void inTreeSide() { events[ 0 ].store( 2 ); }
};
}

struct FxBranch
{
#if FX_ATOMIC
    std::atomic<uint64_t> calls { 0 };
#else
    FxNotedModel calls;
#endif
#ifdef FX_WIDE
    std::atomic<uint64_t> both { 0 };
#else
    std::atomic<uint32_t> both { 0 };
#endif
    void eitherBranch() { calls.store( 3 ); }
    void bothStd() { both.store( 4 ); }
};
