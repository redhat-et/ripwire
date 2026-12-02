// g1_libstdcxx_probe.cpp — the standard-library half of the G1 fixture (CMakeLists.txt, ripwire_asan_fixture).
//
// Built only under -DRIPWIRE_ASAN=ON, with EXACTLY the flags and libstdc++ ignorelist the ripwire binary gets (it rides
// the same RIPWIRE_OWNED_CXX_TARGETS list), and run by the fixture target before the ripwire self-run. Each block below
// orders strings the way ordinary code does — no explicit comparator — with the SHORTER operand on the left and a
// common prefix, which is the one input that reaches libstdc++'s `_S_compare( n1, n2 )` and computes `n1 - n2` in
// size_type. That wrap is defined C++, but G1's Clang-only `integer` group reports it and -fno-sanitize-recover=all
// turns the report into an abort, so this probe exits 0 only while the ignorelist covers every header that carries
// the idiom: <string_view> (the top-level header, PR #964's abort) as well as bits/basic_string.h.
//
// libc++ (every macOS leg) computes the same order without the subtraction, so there this probe is green by
// construction and proves nothing about the ignorelist; the Linux asan leg (clang + libstdc++) is the leg it binds.
// The inputs are derived from argc so no compare is folded away at -O2.

#include <algorithm>
#include <compare>
#include <cstdio>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

int main( int argc, char** )
{
    const std::size_t stem = static_cast<std::size_t>( argc ) + 1;   // argc == 1 under the fixture → 2
    const std::string text = "abcdef";
    int failures = 0;

    // (1) std::ranges::binary_search over std::string elements with a std::string_view probe — PR #964's shape
    // (ingest_sidecap.h parameterBinds): ranges::less( string&, const string_view& ) → string_view operator<=>
    // → compare → _S_compare( 2, 3 ) on the "ab" element.
    std::vector<std::string> names = { text.substr( 0, stem ), text.substr( 0, stem + 2 ), text.substr( 0, stem + 3 ) };
    const std::string probeText = text.substr( 0, stem + 1 );
    const std::string_view probe = probeText;
    if( std::ranges::binary_search( names, probe ) )
    {
        std::fputs( "g1-libstdcxx-probe: binary_search found a probe the table does not hold\n", stderr );
        ++failures;
    }

    // (2) operator<=> between two string_views, shorter on the left.
    const std::string_view shorter = std::string_view( text ).substr( 0, stem );
    const std::string_view longer = std::string_view( text ).substr( 0, stem + 1 );
    if( ( shorter <=> longer ) != std::strong_ordering::less )
    {
        std::fputs( "g1-libstdcxx-probe: a shorter prefix <=> its extension is not less\n", stderr );
        ++failures;
    }

    // (3) std::sort over std::string_view with the DEFAULT comparator: every pair here shares a prefix, so the
    // insertion pass compares a shorter left operand against a longer right one.
    std::vector<std::string_view> views = { std::string_view( text ).substr( 0, stem + 2 ), std::string_view( text ).substr( 0, stem ),
                                            std::string_view( text ).substr( 0, stem + 3 ), std::string_view( text ).substr( 0, stem + 1 ) };
    std::sort( views.begin(), views.end() );
    if( !std::is_sorted( views.begin(), views.end(), []( std::string_view a, std::string_view b ) { return a.size() < b.size(); } ) )
    {
        std::fputs( "g1-libstdcxx-probe: std::sort did not order the prefix chain by length\n", stderr );
        ++failures;
    }

    if( failures != 0 )
    {
        return 1;
    }
    std::fputs( "g1-libstdcxx-probe: 3 default-order string compares (ranges::binary_search string vs string_view, "
                "string_view <=>, std::sort over string_view) ran clean under G1\n", stdout );
    return 0;
}
