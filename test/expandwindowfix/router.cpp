// expandwindowfix: the EXPAND-WINDOW gate's corpus (test/expandwindowcheck.sh). Generated once; edit by hand.
int helperStep( int v );

int longRouter( int mode, int seed )
{
    int head1 = helperStep( seed + 1 );
    int head2 = helperStep( seed + 2 );
    int head3 = helperStep( seed + 3 );
    int head4 = helperStep( seed + 4 );
    int head5 = helperStep( seed + 5 );
    int head6 = helperStep( seed + 6 );
    int head7 = helperStep( seed + 7 );
    int head8 = helperStep( seed + 8 );
    int head9 = helperStep( seed + 9 );
    int head10 = helperStep( seed + 10 );
    int head11 = helperStep( seed + 11 );
    int head12 = helperStep( seed + 12 );
    int head13 = helperStep( seed + 13 );
    int head14 = helperStep( seed + 14 );
    int head15 = helperStep( seed + 15 );
    int head16 = helperStep( seed + 16 );
    int head17 = helperStep( seed + 17 );
    int head18 = helperStep( seed + 18 );
    int head19 = helperStep( seed + 19 );
    int head20 = helperStep( seed + 20 );
    int head21 = helperStep( seed + 21 );
    int head22 = helperStep( seed + 22 );
    int head23 = helperStep( seed + 23 );
    int head24 = helperStep( seed + 24 );
    int head25 = helperStep( seed + 25 );
    int head26 = helperStep( seed + 26 );
    int head27 = helperStep( seed + 27 );
    int head28 = helperStep( seed + 28 );
    int head29 = helperStep( seed + 29 );
    int head30 = helperStep( seed + 30 );
    int head31 = helperStep( seed + 31 );
    int head32 = helperStep( seed + 32 );
    int head33 = helperStep( seed + 33 );
    int head34 = helperStep( seed + 34 );
    int head35 = helperStep( seed + 35 );
    int head36 = helperStep( seed + 36 );
    int acc = 0;
    if( mode == 1 )
    {
        acc += head2 * 1;
        acc += head3 * 2;
        acc += head4 * 3;
        acc += head5 * 4;
        acc += head6 * 5;
        acc += head7 * 6;
        acc += head8 * 7;
        acc += head9 * 8;
        return acc + 1;
    }
    if( mode == 2 )
    {
        acc += head3 * 1;
        acc += head5 * 2;
        acc += head7 * 3;
        acc += head9 * 4;
        acc += head11 * 5;
        acc += head13 * 6;
        acc += head15 * 7;
        acc += head17 * 8;
        return acc + 2;
    }
    if( mode == 3 )
    {
        acc += head4 * 1;
        acc += head7 * 2;
        acc += head10 * 3;
        acc += head13 * 4;
        acc += head16 * 5;
        acc += head19 * 6;
        acc += head22 * 7;
        acc += head25 * 8;
        return acc + 3;
    }
    if( mode == 4 )
    {
        acc += head5 * 1;
        acc += head9 * 2;
        acc += head13 * 3;
        acc += head17 * 4;
        acc += head21 * 5;
        acc += head25 * 6;
        acc += head29 * 7;
        acc += head33 * 8;
        return acc + 4;
    }
    if( mode == 5 )
    {
        acc += head6 * 1;
        acc += head11 * 2;
        acc += head16 * 3;
        acc += head21 * 4;
        acc += head26 * 5;
        acc += head31 * 6;
        acc += head36 * 7;
        acc += head5 * 8;
        return acc + 5;
    }
    if( mode == 6 )
    {
        acc += head7 * 1;
        acc += head13 * 2;
        acc += head19 * 3;
        acc += head25 * 4;
        acc += head31 * 5;
        acc += head1 * 6;
        acc += head7 * 7;
        acc += head13 * 8;
        return acc + 6;
    }
    if( mode == 7 )
    {
        acc += head8 * 1;
        acc += head15 * 2;
        acc += head22 * 3;
        acc += head29 * 4;
        acc += head36 * 5;
        acc += head7 * 6;
        acc += head14 * 7;
        acc += head21 * 8;
        return acc + 7;
    }
    if( mode == 8 )
    {
        acc += head9 * 1;
        acc += head17 * 2;
        acc += head25 * 3;
        acc += head33 * 4;
        acc += head5 * 5;
        acc += head13 * 6;
        acc += head21 * 7;
        acc += head29 * 8;
        return acc + 8;
    }
    for( int k = 0; k < seed; ++k )
    {
        acc ^= k * 1;
        acc ^= k * 2;
        acc ^= k * 3;
        acc ^= k * 4;
        acc ^= k * 5;
        acc ^= k * 6;
    }
    return acc;
}

int shortHelper( int v )
{
    v += 1;
    v += 2;
    v += 3;
    v += 4;
    v += 5;
    v += 6;
    v += 7;
    v += 8;
    v += 9;
    v += 10;
    v += 11;
    v += 12;
    v += 13;
    v += 14;
    return v;
}


// filler: the file is several times the body, so the bundle (not the whole file) is the cheaper serving
int routerFiller1( int v )
{
    v = v * 1 + 1;
    v = v * 1 + 2;
    v = v * 1 + 3;
    v = v * 1 + 4;
    v = v * 1 + 5;
    v = v * 1 + 6;
    v = v * 1 + 7;
    v = v * 1 + 8;
    v = v * 1 + 9;
    v = v * 1 + 10;
    v = v * 1 + 11;
    v = v * 1 + 12;
    return v;
}

int routerFiller2( int v )
{
    v = v * 2 + 1;
    v = v * 2 + 2;
    v = v * 2 + 3;
    v = v * 2 + 4;
    v = v * 2 + 5;
    v = v * 2 + 6;
    v = v * 2 + 7;
    v = v * 2 + 8;
    v = v * 2 + 9;
    v = v * 2 + 10;
    v = v * 2 + 11;
    v = v * 2 + 12;
    return v;
}

int routerFiller3( int v )
{
    v = v * 3 + 1;
    v = v * 3 + 2;
    v = v * 3 + 3;
    v = v * 3 + 4;
    v = v * 3 + 5;
    v = v * 3 + 6;
    v = v * 3 + 7;
    v = v * 3 + 8;
    v = v * 3 + 9;
    v = v * 3 + 10;
    v = v * 3 + 11;
    v = v * 3 + 12;
    return v;
}

int routerFiller4( int v )
{
    v = v * 4 + 1;
    v = v * 4 + 2;
    v = v * 4 + 3;
    v = v * 4 + 4;
    v = v * 4 + 5;
    v = v * 4 + 6;
    v = v * 4 + 7;
    v = v * 4 + 8;
    v = v * 4 + 9;
    v = v * 4 + 10;
    v = v * 4 + 11;
    v = v * 4 + 12;
    return v;
}

int routerFiller5( int v )
{
    v = v * 5 + 1;
    v = v * 5 + 2;
    v = v * 5 + 3;
    v = v * 5 + 4;
    v = v * 5 + 5;
    v = v * 5 + 6;
    v = v * 5 + 7;
    v = v * 5 + 8;
    v = v * 5 + 9;
    v = v * 5 + 10;
    v = v * 5 + 11;
    v = v * 5 + 12;
    return v;
}

int routerFiller6( int v )
{
    v = v * 6 + 1;
    v = v * 6 + 2;
    v = v * 6 + 3;
    v = v * 6 + 4;
    v = v * 6 + 5;
    v = v * 6 + 6;
    v = v * 6 + 7;
    v = v * 6 + 8;
    v = v * 6 + 9;
    v = v * 6 + 10;
    v = v * 6 + 11;
    v = v * 6 + 12;
    return v;
}

int routerFiller7( int v )
{
    v = v * 7 + 1;
    v = v * 7 + 2;
    v = v * 7 + 3;
    v = v * 7 + 4;
    v = v * 7 + 5;
    v = v * 7 + 6;
    v = v * 7 + 7;
    v = v * 7 + 8;
    v = v * 7 + 9;
    v = v * 7 + 10;
    v = v * 7 + 11;
    v = v * 7 + 12;
    return v;
}

int routerFiller8( int v )
{
    v = v * 8 + 1;
    v = v * 8 + 2;
    v = v * 8 + 3;
    v = v * 8 + 4;
    v = v * 8 + 5;
    v = v * 8 + 6;
    v = v * 8 + 7;
    v = v * 8 + 8;
    v = v * 8 + 9;
    v = v * 8 + 10;
    v = v * 8 + 11;
    v = v * 8 + 12;
    return v;
}

int routerFiller9( int v )
{
    v = v * 9 + 1;
    v = v * 9 + 2;
    v = v * 9 + 3;
    v = v * 9 + 4;
    v = v * 9 + 5;
    v = v * 9 + 6;
    v = v * 9 + 7;
    v = v * 9 + 8;
    v = v * 9 + 9;
    v = v * 9 + 10;
    v = v * 9 + 11;
    v = v * 9 + 12;
    return v;
}

int routerFiller10( int v )
{
    v = v * 10 + 1;
    v = v * 10 + 2;
    v = v * 10 + 3;
    v = v * 10 + 4;
    v = v * 10 + 5;
    v = v * 10 + 6;
    v = v * 10 + 7;
    v = v * 10 + 8;
    v = v * 10 + 9;
    v = v * 10 + 10;
    v = v * 10 + 11;
    v = v * 10 + 12;
    return v;
}

int routerFiller11( int v )
{
    v = v * 11 + 1;
    v = v * 11 + 2;
    v = v * 11 + 3;
    v = v * 11 + 4;
    v = v * 11 + 5;
    v = v * 11 + 6;
    v = v * 11 + 7;
    v = v * 11 + 8;
    v = v * 11 + 9;
    v = v * 11 + 10;
    v = v * 11 + 11;
    v = v * 11 + 12;
    return v;
}

int routerFiller12( int v )
{
    v = v * 12 + 1;
    v = v * 12 + 2;
    v = v * 12 + 3;
    v = v * 12 + 4;
    v = v * 12 + 5;
    v = v * 12 + 6;
    v = v * 12 + 7;
    v = v * 12 + 8;
    v = v * 12 + 9;
    v = v * 12 + 10;
    v = v * 12 + 11;
    v = v * 12 + 12;
    return v;
}

int routerFiller13( int v )
{
    v = v * 13 + 1;
    v = v * 13 + 2;
    v = v * 13 + 3;
    v = v * 13 + 4;
    v = v * 13 + 5;
    v = v * 13 + 6;
    v = v * 13 + 7;
    v = v * 13 + 8;
    v = v * 13 + 9;
    v = v * 13 + 10;
    v = v * 13 + 11;
    v = v * 13 + 12;
    return v;
}

int routerFiller14( int v )
{
    v = v * 14 + 1;
    v = v * 14 + 2;
    v = v * 14 + 3;
    v = v * 14 + 4;
    v = v * 14 + 5;
    v = v * 14 + 6;
    v = v * 14 + 7;
    v = v * 14 + 8;
    v = v * 14 + 9;
    v = v * 14 + 10;
    v = v * 14 + 11;
    v = v * 14 + 12;
    return v;
}

int routerFiller15( int v )
{
    v = v * 15 + 1;
    v = v * 15 + 2;
    v = v * 15 + 3;
    v = v * 15 + 4;
    v = v * 15 + 5;
    v = v * 15 + 6;
    v = v * 15 + 7;
    v = v * 15 + 8;
    v = v * 15 + 9;
    v = v * 15 + 10;
    v = v * 15 + 11;
    v = v * 15 + 12;
    return v;
}

int routerFiller16( int v )
{
    v = v * 16 + 1;
    v = v * 16 + 2;
    v = v * 16 + 3;
    v = v * 16 + 4;
    v = v * 16 + 5;
    v = v * 16 + 6;
    v = v * 16 + 7;
    v = v * 16 + 8;
    v = v * 16 + 9;
    v = v * 16 + 10;
    v = v * 16 + 11;
    v = v * 16 + 12;
    return v;
}

int routerFiller17( int v )
{
    v = v * 17 + 1;
    v = v * 17 + 2;
    v = v * 17 + 3;
    v = v * 17 + 4;
    v = v * 17 + 5;
    v = v * 17 + 6;
    v = v * 17 + 7;
    v = v * 17 + 8;
    v = v * 17 + 9;
    v = v * 17 + 10;
    v = v * 17 + 11;
    v = v * 17 + 12;
    return v;
}

int routerFiller18( int v )
{
    v = v * 18 + 1;
    v = v * 18 + 2;
    v = v * 18 + 3;
    v = v * 18 + 4;
    v = v * 18 + 5;
    v = v * 18 + 6;
    v = v * 18 + 7;
    v = v * 18 + 8;
    v = v * 18 + 9;
    v = v * 18 + 10;
    v = v * 18 + 11;
    v = v * 18 + 12;
    return v;
}

int routerFiller19( int v )
{
    v = v * 19 + 1;
    v = v * 19 + 2;
    v = v * 19 + 3;
    v = v * 19 + 4;
    v = v * 19 + 5;
    v = v * 19 + 6;
    v = v * 19 + 7;
    v = v * 19 + 8;
    v = v * 19 + 9;
    v = v * 19 + 10;
    v = v * 19 + 11;
    v = v * 19 + 12;
    return v;
}

int routerFiller20( int v )
{
    v = v * 20 + 1;
    v = v * 20 + 2;
    v = v * 20 + 3;
    v = v * 20 + 4;
    v = v * 20 + 5;
    v = v * 20 + 6;
    v = v * 20 + 7;
    v = v * 20 + 8;
    v = v * 20 + 9;
    v = v * 20 + 10;
    v = v * 20 + 11;
    v = v * 20 + 12;
    return v;
}

int routerFiller21( int v )
{
    v = v * 21 + 1;
    v = v * 21 + 2;
    v = v * 21 + 3;
    v = v * 21 + 4;
    v = v * 21 + 5;
    v = v * 21 + 6;
    v = v * 21 + 7;
    v = v * 21 + 8;
    v = v * 21 + 9;
    v = v * 21 + 10;
    v = v * 21 + 11;
    v = v * 21 + 12;
    return v;
}

int routerFiller22( int v )
{
    v = v * 22 + 1;
    v = v * 22 + 2;
    v = v * 22 + 3;
    v = v * 22 + 4;
    v = v * 22 + 5;
    v = v * 22 + 6;
    v = v * 22 + 7;
    v = v * 22 + 8;
    v = v * 22 + 9;
    v = v * 22 + 10;
    v = v * 22 + 11;
    v = v * 22 + 12;
    return v;
}

int routerFiller23( int v )
{
    v = v * 23 + 1;
    v = v * 23 + 2;
    v = v * 23 + 3;
    v = v * 23 + 4;
    v = v * 23 + 5;
    v = v * 23 + 6;
    v = v * 23 + 7;
    v = v * 23 + 8;
    v = v * 23 + 9;
    v = v * 23 + 10;
    v = v * 23 + 11;
    v = v * 23 + 12;
    return v;
}

int routerFiller24( int v )
{
    v = v * 24 + 1;
    v = v * 24 + 2;
    v = v * 24 + 3;
    v = v * 24 + 4;
    v = v * 24 + 5;
    v = v * 24 + 6;
    v = v * 24 + 7;
    v = v * 24 + 8;
    v = v * 24 + 9;
    v = v * 24 + 10;
    v = v * 24 + 11;
    v = v * 24 + 12;
    return v;
}

int routerFiller25( int v )
{
    v = v * 25 + 1;
    v = v * 25 + 2;
    v = v * 25 + 3;
    v = v * 25 + 4;
    v = v * 25 + 5;
    v = v * 25 + 6;
    v = v * 25 + 7;
    v = v * 25 + 8;
    v = v * 25 + 9;
    v = v * 25 + 10;
    v = v * 25 + 11;
    v = v * 25 + 12;
    return v;
}

int routerFiller26( int v )
{
    v = v * 26 + 1;
    v = v * 26 + 2;
    v = v * 26 + 3;
    v = v * 26 + 4;
    v = v * 26 + 5;
    v = v * 26 + 6;
    v = v * 26 + 7;
    v = v * 26 + 8;
    v = v * 26 + 9;
    v = v * 26 + 10;
    v = v * 26 + 11;
    v = v * 26 + 12;
    return v;
}

int routerFiller27( int v )
{
    v = v * 27 + 1;
    v = v * 27 + 2;
    v = v * 27 + 3;
    v = v * 27 + 4;
    v = v * 27 + 5;
    v = v * 27 + 6;
    v = v * 27 + 7;
    v = v * 27 + 8;
    v = v * 27 + 9;
    v = v * 27 + 10;
    v = v * 27 + 11;
    v = v * 27 + 12;
    return v;
}

int routerFiller28( int v )
{
    v = v * 28 + 1;
    v = v * 28 + 2;
    v = v * 28 + 3;
    v = v * 28 + 4;
    v = v * 28 + 5;
    v = v * 28 + 6;
    v = v * 28 + 7;
    v = v * 28 + 8;
    v = v * 28 + 9;
    v = v * 28 + 10;
    v = v * 28 + 11;
    v = v * 28 + 12;
    return v;
}

int routerFiller29( int v )
{
    v = v * 29 + 1;
    v = v * 29 + 2;
    v = v * 29 + 3;
    v = v * 29 + 4;
    v = v * 29 + 5;
    v = v * 29 + 6;
    v = v * 29 + 7;
    v = v * 29 + 8;
    v = v * 29 + 9;
    v = v * 29 + 10;
    v = v * 29 + 11;
    v = v * 29 + 12;
    return v;
}

int routerFiller30( int v )
{
    v = v * 30 + 1;
    v = v * 30 + 2;
    v = v * 30 + 3;
    v = v * 30 + 4;
    v = v * 30 + 5;
    v = v * 30 + 6;
    v = v * 30 + 7;
    v = v * 30 + 8;
    v = v * 30 + 9;
    v = v * 30 + 10;
    v = v * 30 + 11;
    v = v * 30 + 12;
    return v;
}

int routerFiller31( int v )
{
    v = v * 31 + 1;
    v = v * 31 + 2;
    v = v * 31 + 3;
    v = v * 31 + 4;
    v = v * 31 + 5;
    v = v * 31 + 6;
    v = v * 31 + 7;
    v = v * 31 + 8;
    v = v * 31 + 9;
    v = v * 31 + 10;
    v = v * 31 + 11;
    v = v * 31 + 12;
    return v;
}

int routerFiller32( int v )
{
    v = v * 32 + 1;
    v = v * 32 + 2;
    v = v * 32 + 3;
    v = v * 32 + 4;
    v = v * 32 + 5;
    v = v * 32 + 6;
    v = v * 32 + 7;
    v = v * 32 + 8;
    v = v * 32 + 9;
    v = v * 32 + 10;
    v = v * 32 + 11;
    v = v * 32 + 12;
    return v;
}

int routerFiller33( int v )
{
    v = v * 33 + 1;
    v = v * 33 + 2;
    v = v * 33 + 3;
    v = v * 33 + 4;
    v = v * 33 + 5;
    v = v * 33 + 6;
    v = v * 33 + 7;
    v = v * 33 + 8;
    v = v * 33 + 9;
    v = v * 33 + 10;
    v = v * 33 + 11;
    v = v * 33 + 12;
    return v;
}

int routerFiller34( int v )
{
    v = v * 34 + 1;
    v = v * 34 + 2;
    v = v * 34 + 3;
    v = v * 34 + 4;
    v = v * 34 + 5;
    v = v * 34 + 6;
    v = v * 34 + 7;
    v = v * 34 + 8;
    v = v * 34 + 9;
    v = v * 34 + 10;
    v = v * 34 + 11;
    v = v * 34 + 12;
    return v;
}

int routerFiller35( int v )
{
    v = v * 35 + 1;
    v = v * 35 + 2;
    v = v * 35 + 3;
    v = v * 35 + 4;
    v = v * 35 + 5;
    v = v * 35 + 6;
    v = v * 35 + 7;
    v = v * 35 + 8;
    v = v * 35 + 9;
    v = v * 35 + 10;
    v = v * 35 + 11;
    v = v * 35 + 12;
    return v;
}

int routerFiller36( int v )
{
    v = v * 36 + 1;
    v = v * 36 + 2;
    v = v * 36 + 3;
    v = v * 36 + 4;
    v = v * 36 + 5;
    v = v * 36 + 6;
    v = v * 36 + 7;
    v = v * 36 + 8;
    v = v * 36 + 9;
    v = v * 36 + 10;
    v = v * 36 + 11;
    v = v * 36 + 12;
    return v;
}

int routerFiller37( int v )
{
    v = v * 37 + 1;
    v = v * 37 + 2;
    v = v * 37 + 3;
    v = v * 37 + 4;
    v = v * 37 + 5;
    v = v * 37 + 6;
    v = v * 37 + 7;
    v = v * 37 + 8;
    v = v * 37 + 9;
    v = v * 37 + 10;
    v = v * 37 + 11;
    v = v * 37 + 12;
    return v;
}

int routerFiller38( int v )
{
    v = v * 38 + 1;
    v = v * 38 + 2;
    v = v * 38 + 3;
    v = v * 38 + 4;
    v = v * 38 + 5;
    v = v * 38 + 6;
    v = v * 38 + 7;
    v = v * 38 + 8;
    v = v * 38 + 9;
    v = v * 38 + 10;
    v = v * 38 + 11;
    v = v * 38 + 12;
    return v;
}

int routerFiller39( int v )
{
    v = v * 39 + 1;
    v = v * 39 + 2;
    v = v * 39 + 3;
    v = v * 39 + 4;
    v = v * 39 + 5;
    v = v * 39 + 6;
    v = v * 39 + 7;
    v = v * 39 + 8;
    v = v * 39 + 9;
    v = v * 39 + 10;
    v = v * 39 + 11;
    v = v * 39 + 12;
    return v;
}

int routerFiller40( int v )
{
    v = v * 40 + 1;
    v = v * 40 + 2;
    v = v * 40 + 3;
    v = v * 40 + 4;
    v = v * 40 + 5;
    v = v * 40 + 6;
    v = v * 40 + 7;
    v = v * 40 + 8;
    v = v * 40 + 9;
    v = v * 40 + 10;
    v = v * 40 + 11;
    v = v * 40 + 12;
    return v;
}

