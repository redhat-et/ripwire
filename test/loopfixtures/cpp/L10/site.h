#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <ranges>
#include <string>
#include <vector>

// L10 a find over a named constant table per name: the operand is a constant (src/ingest_binds.h:354 at 9c53d4283, reduced).
inline constexpr std::array<std::string_view, 5> kReserved = { "self", "this", "super", "cls", "new" };
std::vector<std::string_view> names();
int reservedCount()
{
    const std::vector<std::string_view> ns = names();
    int                                 n  = 0;
    for( const std::string_view name : ns )
    {
        n += std::find( kReserved.begin(), kReserved.end(), name ) != kReserved.end() ? 1 : 0;
    }
    return n;
}
