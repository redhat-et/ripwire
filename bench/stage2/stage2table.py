# stage2table.py — a fitted LambdaMART model (bench/ltr/lambdamart.py) as the ripwire.stage2_trees/v1 table the binary reads
# (src/forstage2learn.h; gen_header.py compiles it in). Thresholds are the float32 bit patterns, leaves fixed point at 2^-SHIFT.
# train.py (the shipped table) and pooled/pool_fit.py (the pooled tables) both write through here.
import struct

SHIFT = 20

def flat( m ):
    feat, thr, left, right, leaves, roots = [], [], [], [], [], []
    for t in m.trees:
        base_node, base_leaf = len( feat ), len( leaves )
        roots.append( -1 - base_leaf if not t.feature else base_node )
        for k in range( len( t.feature ) ):
            feat.append( t.feature[k] ); thr.append( struct.unpack( "<I", struct.pack( "<f", t.threshold[k] ) )[0] )
            ch = lambda c: base_node + c if c >= 0 else -1 - ( base_leaf + ( -1 - c ) )
            left.append( ch( t.left[k] ) ); right.append( ch( t.right[k] ) )
        leaves += [ int( round( v * ( 1 << SHIFT ) ) ) for v in t.leaf ]
    return feat, thr, left, right, leaves, roots

def write_table( m, nfeat, path ):
    feat, thr, left, right, leaves, roots = flat( m )
    with open( path, "w" ) as f:
        f.write( f"ripwire.stage2_trees/v1\n{nfeat} {SHIFT} 0 0 {len( roots )} {len( feat )} {len( leaves )}\n" )   # F, leaf shift, init feature/weight, T, N, L
        f.write( " ".join( map( str, roots ) ) + "\n" )
        for k in range( len( feat ) ): f.write( f"{feat[k]} {thr[k]} {left[k]} {right[k]}\n" )
        f.write( " ".join( map( str, leaves ) ) + "\n" )
