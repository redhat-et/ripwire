#include "source.h"
int RunAll( int pick )
{
    DiskSource disk;
    NetSource net;
    MemSource mem;
    CacheSource cache;
    PipeSource pipe;
    HttpSource http;
    FileSource file;
    ZipSource zip;
    ShmSource shm;
    GcsSource gcs;
    S3Source s3;
    FtpSource ftp;
    Source* s = nullptr;
    if( pick == 0 ) { s = &disk; }
    if( pick == 1 ) { s = &net; }
    if( pick == 2 ) { s = &mem; }
    if( pick == 3 ) { s = &cache; }
    if( pick == 4 ) { s = &pipe; }
    if( pick == 5 ) { s = &http; }
    if( pick == 6 ) { s = &file; }
    if( pick == 7 ) { s = &zip; }
    if( pick == 8 ) { s = &shm; }
    if( pick == 9 ) { s = &gcs; }
    if( pick == 10 ) { s = &s3; }
    if( pick == 11 ) { s = &ftp; }
    return s != nullptr ? 0 : 1;
}
int main() { return RunAll( 0 ); }
