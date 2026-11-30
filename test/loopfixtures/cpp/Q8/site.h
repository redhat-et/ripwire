#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <ranges>
#include <string>
#include <vector>

// FP shape 8 (src/silentcap.h:312 markAngles, reduced): a FnScan built per function zero-fills a file-sized vector, so the
// cost is tokens x functions. S1 does not read assign( n, v ) as a whole pass; reported, not scored.
struct FnScan
{
    std::vector<unsigned char> angle;
};
struct Fn
{
    int begin = 0;
};
std::vector<Fn> functionsOf();
std::size_t     tokenCount();
int markAll()
{
    const std::vector<Fn> fns  = functionsOf();
    const std::size_t     n    = tokenCount();
    int                   sum  = 0;
    for( const Fn& fn : fns )
    {
        FnScan scan;
        scan.angle.assign( n, 0 );   // SITE
        sum += fn.begin + int( scan.angle.size() );
    }
    return sum;
}
