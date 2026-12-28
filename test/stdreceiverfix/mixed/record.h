// (M1) two classes named FxRecord: one writes `calls` as std::atomic, the other as the in-tree FxNotedModel. The field tables key a
// member by the bare class name, so the std declaration proves nothing and both calls keep main's answer (stdSide's included:
// Rule 2b types "FxRecord#calls" as FxNotedModel, a pre-existing mis-narrow this lane leaves alone).
#pragma once
#include "model.h"
#include <atomic>
#include <cstdint>

struct FxRecord
{
    std::atomic<uint64_t> calls { 0 };
    void stdSide() { calls.store( 1 ); }
};
namespace other
{
struct FxRecord
{
    FxNotedModel calls;
    void inTreeSide() { calls.store( 2 ); }
};
}
