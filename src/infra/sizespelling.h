#pragma once

// sizespelling.h — a memory size spelled for READING, not for typing back. memguard::limitSpelling spells a limit in whole
// MiB ("10650M") because that is a value --max-memory= accepts; this spelling is for a figure the reader only weighs, such
// as the machine-derived default a stderr line mentions. --max-memory's grammar (cli.h parseByteSize) takes no decimal,
// so a value an agent might paste back into --max-memory= must never use this spelling.

#include <cstdint>
#include <string>

namespace rw
{
// Whole MiB rounded up (the same count limitSpelling prints); from 1024 MiB on, GiB with one decimal rounded half-up
// ("10.4G" for 10650 MiB, "1.3G" for exactly 1.25 GiB), below that the whole-MiB form ("1023M").
inline std::string readableSizeSpelling( std::uint64_t bytes )
{
    constexpr std::uint64_t kMiB    = 1024ull * 1024ull;
    const std::uint64_t     mib     = bytes / kMiB + ( bytes % kMiB != 0 ? 1 : 0 );
    if( mib < 1024 )
    {
        return std::to_string( mib ) + "M";
    }
    const std::uint64_t tenthsOfGiB = ( mib * 10 + 512 ) / 1024;   // mib <= 2^44, so mib * 10 cannot overflow
    return std::to_string( tenthsOfGiB / 10 ) + "." + std::to_string( tenthsOfGiB % 10 ) + "G";
}
} // namespace rw
