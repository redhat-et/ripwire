// sizespelling_unit.cpp — the (S) half of test/memguardcheck.sh: rw::readableSizeSpelling (src/infra/sizespelling.h) on
// both sides of 1024 MiB. The default limit narrowedLine names is machine-derived (65% of RAM or the cgroup's memory.max),
// so no one host reaches both sides of the switch; each side, the half-up tie and the carry into the whole GiB are pinned
// here on synthetic sizes. Exit 0 = every case holds; the driver FAILs when it ran no case.

#include "infra/sizespelling.h"

#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>

namespace
{

int failures = 0;
int cases    = 0;

constexpr std::uint64_t kMiB = 1024ull * 1024ull;

void expectSpelling( std::string_view what, std::uint64_t bytes, std::string_view want )
{
    const std::string got = rw::readableSizeSpelling( bytes );
    ++cases;
    failures += got == want ? 0 : 1;
    std::puts( ( std::string( got == want ? "  PASS  " : "  FAIL  " ) + std::string( what ) + ": " + got + " (want " + std::string( want ) + ")" ).c_str() );
}

} // namespace

int main()
{
    expectSpelling( "1023 MiB stays in whole MiB", 1023 * kMiB, "1023M" );
    expectSpelling( "64 MiB (the --max-memory floor) stays in whole MiB", 64 * kMiB, "64M" );
    expectSpelling( "a byte past 1022 MiB rounds UP to 1023M, as limitSpelling does", 1022 * kMiB + 1, "1023M" );
    expectSpelling( "1024 MiB is the first G spelling", 1024 * kMiB, "1.0G" );
    expectSpelling( "a byte past 1023 MiB rounds up to 1024 MiB, so it is G too", 1023 * kMiB + 1, "1.0G" );
    expectSpelling( "65% of 16 GiB (10650 MiB, the M2's default) is 10.4G", 17179869184ull / 100 * 65, "10.4G" );
    expectSpelling( "65% of 8 GiB is 5.2G", 8589934592ull / 100 * 65, "5.2G" );
    expectSpelling( "1280 MiB is exactly 1.25 GiB: the tie rounds half-UP", 1280 * kMiB, "1.3G" );
    expectSpelling( "1279 MiB is under the tie: 1.2G", 1279 * kMiB, "1.2G" );
    expectSpelling( "10239 MiB carries into the whole GiB: 10.0G, never 9.10G", 10239 * kMiB, "10.0G" );
    expectSpelling( "65% of 512 GiB is 332.8G", 549755813888ull / 100 * 65, "332.8G" );
    if( cases == 0 )
    {
        std::puts( "  FAIL  no case ran" );
        return 1;
    }
    return failures == 0 ? 0 : 1;
}
