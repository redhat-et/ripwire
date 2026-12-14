/* exportmacrofix/pos/point.c — the same head shape in C: an export macro between `struct` and the tag. */
typedef struct GEO_EXPORT GeoPoint
{
    int x;
    int y;
} GeoPoint;

struct GEO_EXPORT GeoBox
{
    struct GeoPoint lo;
    struct GeoPoint hi;
};

int geoArea( const struct GeoBox* box )
{
    return ( box->hi.x - box->lo.x ) * ( box->hi.y - box->lo.y );
}
