#pragma once
// DISPATCH-OWNER-CACHE fixture: one interface with 12 implementations, so the production test the hoist
// moved out of the per-candidate loop is asked 12 times over one pair of corpus passes.
struct Source
{
    virtual ~Source() {}
    virtual int Fetch( int k ) = 0;
};
struct DiskSource : Source
{
    int Fetch( int k ) override;
};
struct NetSource : Source
{
    int Fetch( int k ) override;
};
struct MemSource : Source
{
    int Fetch( int k ) override;
};
struct CacheSource : Source
{
    int Fetch( int k ) override;
};
struct PipeSource : Source
{
    int Fetch( int k ) override;
};
struct HttpSource : Source
{
    int Fetch( int k ) override;
};
struct FileSource : Source
{
    int Fetch( int k ) override;
};
struct ZipSource : Source
{
    int Fetch( int k ) override;
};
struct ShmSource : Source
{
    int Fetch( int k ) override;
};
struct GcsSource : Source
{
    int Fetch( int k ) override;
};
struct S3Source : Source
{
    int Fetch( int k ) override;
};
struct FtpSource : Source
{
    int Fetch( int k ) override;
};
