#!/usr/bin/env python3
# prefix.py — how many rows of a PageRank order are provably in the fixed point's order (#147). Reads what a binary built with
# dump.patch wrote, and the map the same run printed. bench/rankcertify/README.md has the derivation and the results.
#
#   RIPWIRE_PR_DUMP=/tmp/rank ./ripwire CORPUS --no-cache --page-bytes=0 > /tmp/map.xml
#   python3 -I bench/rankcertify/prefix.py NAME /tmp/map.xml /tmp/rank.0
import array
import re
import struct
import sys

HEADER = struct.Struct( "<5Q10d" )
FIELDS = ( "nodeCount edgeCount iterationCount fixedPointIterations rowBoundIterations alpha tolerance residual columnSumMax columnSumMin "
           "priorMass iterationRoundoff residualRoundoff fixedPointResidual rowBoundTail" ).split()
FLOAT_ROUNDOFF = 2.0 ** -24
TOP_K = 200


def readDump( path ):
    with open( path, "rb" ) as file:
        header = dict( zip( FIELDS, HEADER.unpack( file.read( HEADER.size ) ) ) )
        columns = []
        for _ in range( 3 ):
            column = array.array( "d" )
            column.frombytes( file.read( 8 * header[ "nodeCount" ] ) )
            columns.append( column )
    return header, *columns


def shownRows( path ):
    """The ranked rows of the map: a stem="1" row only names the scope of a method row and has no rank."""
    with open( path, encoding="utf-8", errors="replace" ) as file:
        rows = re.findall( r"<s [^>]*>", re.sub( r"<!--.*?-->", "", file.read(), flags=re.S ) )
    return sum( 'stem="1"' not in row for row in rows )


class Order:
    """The ranks as the sort sees them, narrowed to float, ties by id."""

    def __init__( self, header, rank, rowBound ):
        n = len( rank )
        contraction = header[ "alpha" ] * max( header[ "columnSumMax" ], header[ "priorMass" ], 1.0 )
        roundoff = header[ "iterationRoundoff" ] / ( 1.0 - contraction )
        self.narrow = array.array( "f", rank )
        self.ids = sorted( range( n ), key=lambda i: ( -self.narrow[ i ], i ) )
        self.boundTau = contraction / ( 1.0 - contraction ) * header[ "tolerance" ]
        self.boundResidual = contraction / ( 1.0 - contraction ) * ( header[ "residual" ] + header[ "residualRoundoff" ] ) + roundoff
        slack = header[ "rowBoundTail" ] + 2.0 * roundoff
        self.rowError = [ b * ( 1.0 + 1e-9 ) + slack for b in rowBound ]
        # the highest value any row from position k down can have at the fixed point, by the row bound
        self.reachBelow = [ 0.0 ] * ( n + 1 )
        for k in range( n - 1, -1, -1 ):
            i = self.ids[ k ]
            high = self.narrow[ i ] * ( 1.0 + FLOAT_ROUNDOFF ) + self.rowError[ i ]
            self.reachBelow[ k ] = max( self.reachBelow[ k + 1 ], high )

    def gapAbove( self, k, bound ):
        """Row k is above every row under it: one bound for all pairs, so the next row decides."""
        a, b = self.narrow[ self.ids[ k ] ], self.narrow[ self.ids[ k + 1 ] ]
        return a - b > bound + FLOAT_ROUNDOFF * ( a + b )

    def low( self, k ):
        i = self.ids[ k ]
        return self.narrow[ i ] * ( 1.0 - FLOAT_ROUNDOFF ) - self.rowError[ i ]

    def rowAbove( self, k ):
        return self.low( k ) > self.reachBelow[ k + 1 ]

    def isTie( self, k ):
        return self.narrow[ self.ids[ k ] ] == self.narrow[ self.ids[ k + 1 ] ]


def prefixWhere( n, holds ):
    return next( ( k for k in range( n - 1 ) if not holds( k ) ), n )


def measure( name, mapPath, dumpPath ):
    header, rank, fixedPoint, rowBound = readDump( dumpPath )
    n, shown = header[ "nodeCount" ], shownRows( mapPath )
    order = Order( header, rank, rowBound )
    errors = [ abs( a - b ) for a, b in zip( rank, fixedPoint ) ]
    trueIds = sorted( range( n ), key=lambda i: ( -fixedPoint[ i ], i ) )
    out = {
        "corpus": name,
        "rows": n,
        "edges": header[ "edgeCount" ],
        "iterations": header[ "iterationCount" ],
        "residual": f"{header[ 'residual' ]:.3e}",
        "B(tau)": f"{order.boundTau:.3e}",
        "B(r)": f"{order.boundResidual:.3e}",
        "real L1 error": f"{sum( errors ):.2e}",
        "largest row error": f"{max( errors ):.1e}",
        "N by B(tau)": prefixWhere( n, lambda k: order.gapAbove( k, order.boundTau ) ),
        "N by B(r)": prefixWhere( n, lambda k: order.gapAbove( k, order.boundResidual ) ),
        "N by row bound": prefixWhere( n, order.rowAbove ),
        "first tie at row": next( ( k + 1 for k in range( n - 1 ) if order.isTie( k ) ), "none" ),
        "order right through": next( ( k for k in range( n ) if trueIds[ k ] != order.ids[ k ] ), n ),
        "shown": shown,
    }
    head = range( min( TOP_K, n - 1 ) )
    out[ f"first {len( head )}, above all below by B(r)" ] = sum( order.gapAbove( k, order.boundResidual ) for k in head )
    out[ f"first {len( head )}, above all below by row bound" ] = sum( order.rowAbove( k ) for k in head )
    out[ f"first {len( head )}, tied with the next" ] = sum( order.isTie( k ) for k in head )
    out[ f"first {len( head )}, neither" ] = sum( not order.rowAbove( k ) and not order.isTie( k ) for k in head )
    if n > TOP_K:
        out[ "top 200 set by B(r)" ] = int( order.gapAbove( TOP_K - 1, order.boundResidual ) )
        out[ "top 200 set by row bound" ] = int( min( order.low( k ) for k in range( TOP_K ) ) > order.reachBelow[ TOP_K ] )
    for key in ( "iterationRoundoff", "residualRoundoff", "rowBoundTail", "fixedPointResidual" ):
        out[ key ] = f"{header[ key ]:.1e}"
    out[ "column sums - 1" ] = f"{header[ 'columnSumMin' ] - 1.0:.1e} .. {header[ 'columnSumMax' ] - 1.0:.1e}"
    out[ "prior mass - 1" ] = f"{header[ 'priorMass' ] - 1.0:.1e}"
    out[ "row bound iterations" ] = header[ "rowBoundIterations" ]
    out[ "B(r) exceeded" ] = int( sum( errors ) > order.boundResidual )
    out[ "rows past the row bound" ] = sum( e > b for e, b in zip( errors, order.rowError ) )
    return out


def main():
    name, mapPath, *dumps = sys.argv[ 1: ]
    for dumpPath in dumps:
        print( "; ".join( f"{key} {value}" for key, value in measure( name, mapPath, dumpPath ).items() ) )


if __name__ == "__main__":
    main()
