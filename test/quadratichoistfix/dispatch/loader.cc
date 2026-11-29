#include "source.h"
int Clamp( int v ) { return v > 100 ? 100 : v; }
struct Loader
{
    Source* src_;
    explicit Loader( Source* s ) : src_( s ) {}
    int Load( int k );
};
int Loader::Load( int k )
{
    const int raw = src_->Fetch( k );
    const int lim = Clamp( raw );
    return lim > raw ? lim : raw + lim;
}
int DiskSource::Fetch( int k ) { return k * 2; }
int NetSource::Fetch( int k ) { return k * 3; }
int MemSource::Fetch( int k ) { return k * 4; }
int CacheSource::Fetch( int k ) { return k * 5; }
int PipeSource::Fetch( int k ) { return k * 6; }
int HttpSource::Fetch( int k ) { return k * 7; }
int FileSource::Fetch( int k ) { return k * 8; }
int ZipSource::Fetch( int k ) { return k * 9; }
int ShmSource::Fetch( int k ) { return k * 10; }
int GcsSource::Fetch( int k ) { return k * 11; }
int S3Source::Fetch( int k ) { return k * 12; }
int FtpSource::Fetch( int k ) { return k * 13; }
