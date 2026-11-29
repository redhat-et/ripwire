// Shared by every reach fixture: the house readers in reduced form. Each fixture directory is its own tree, so
// reachcheck.sh copies this file into each one beside the fixture's own main.cpp.
#pragma once
#include <cstdio>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

struct Ingest
{
    std::string              root;
    std::vector<std::string> files;
};

inline std::string diskPath( const Ingest& ing, unsigned f )
{
    return ing.root + "/" + ing.files[f];
}

inline std::optional<std::string> readWholeFile( const std::string& path )
{
    std::FILE* fp = std::fopen( path.c_str(), "rb" );
    if( fp == nullptr )
    {
        return std::nullopt;
    }
    std::string out;
    char        buf[4096];
    std::size_t n = 0;
    while( ( n = std::fread( buf, 1, sizeof buf, fp ) ) > 0 )
    {
        out.append( buf, n );
    }
    return std::fclose( fp ) == 0 ? std::optional<std::string>( out ) : std::nullopt;
}

inline std::vector<std::string> gitCommandLines( const std::string& cmd )
{
    std::vector<std::string> lines;
    std::FILE*               p = popen( cmd.c_str(), "r" );
    if( p == nullptr )
    {
        return lines;
    }
    char buf[512];
    while( std::fgets( buf, sizeof buf, p ) != nullptr )
    {
        lines.emplace_back( buf );
    }
    return pclose( p ) == 0 ? lines : std::vector<std::string>{};
}
