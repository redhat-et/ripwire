#!/usr/bin/env python3
# gen_header.py — compile a learned stage-2 table (a `ripwire.stage2_trees/v1` file from train.py) into a C++ header of flat constexpr tables.
#   gen_header.py <model.txt> <out.h>
# The header is src/stage2model_gen.h, read by src/forstage2learn.h (stage2CompiledTrees). The tables are the file's own integers, unchanged:
# a threshold is the float32 bit pattern train.py wrote (go left iff x <= t), a leaf is int64 fixed point (value * 2^leafShift), summed in
# int64 in tree order — the same walk RIPWIRE_STAGE2_MODEL=<file> runs, so the compiled table and the file rank every row alike.
# The file is validated as the binary's loader validates it (stage2detail::parseTrees): a table the loader would refuse is refused here.
import hashlib, os, sys, textwrap

SCHEMA = "ripwire.stage2_trees/v1"
MAX_DEPTH, MAX_TREES, MAX_NODES, MAX_LEAF_SHIFT = 16, 4096, 1 << 20, 30

# The column order of the `ripwire.stage2_features/v3` dump (v2 is its first 30 columns) the table was trained on (the dump's header line after id/path/line/kind/name;
# train.py asserts every dump file carries it). The model file stores only the count; forstage2learn.h static_asserts that its own
# kStage2FeatNames is this list, so a feature reordered or renamed in the source cannot be read by a table trained on the old order.
FEATURE_NAMES = [
    "neglogplace", "place", "filerank", "infilerank", "sizebucket", "hasbody", "body", "body_rel", "cover", "cover_rel", "cover_sqrt",
    "cover_sqrt_rel", "cover_band", "share", "exclusive", "name_in_task", "revcover", "anchor_same", "anchor_cross", "family", "caller_terms",
    "error_type", "nested", "n_inner", "twin_files", "twin_otherdir", "twin_bigger", "decl_def_elsewhere", "file_twin_share", "file_twin_files",
    "title_cover" ]
# A table reads the FIRST F of them (F on its count line): 22 (the v1 vector, before the structure columns) <= F <= all of them. The header
# names the F it reads, so a 22-feature table compiles to the same bytes as before the structure columns existed.
MIN_FEATURES = 22
# The neighbourhood the training dumps were taken with (RIPWIRE_STAGE2=1: the top 20 rows plus every function of the top 5 files) and the
# training note. forstage2learn.h static_asserts the built-in Stage2Params against the first two.
HEAD_ROWS, TOP_FILES = 20, 5
TRAIN_NOTE = ( "bench/stage2/train.py, 100 depth-3 trees (LambdaMART, lr 0.1, min leaf 50) on every fold of the ripwire tune set (2,070 Loc-Bench-style "
               "issues over 123 repos; 1,990 dumped) at 1,200-character queries; bench/stage2/DATA_LOCK.json models_sha256 all.txt" )
# A table's training note is keyed by the table's own sha256, so the header is a function of the table file alone (pipeline.py verify and
# test/forstage2check.sh arm A regenerate it from the file). TRAIN_NOTE is model.txt's (the default until 2026-12-18, now an opt-in);
# REFIT_NOTE is model_pooled_refit.txt's (the 30-column refit, briefly the default, now an opt-in); TITLE_NOTE is model_pooled_title.txt's
# (the default since: the refit with title_cover as column 31). Any other table is named by its digest and says no note is recorded.
REFIT_NOTE = ( "bench/learned/pipeline.py train --table refit, 300 depth-3 trees (LambdaMART, lr 0.1, min leaf 50; 350 fitted, cut on dev-A) on "
               "the tune splits of ten languages (Python's research tune set and nine mined) re-dumped under the pooled first pass "
               "(bench/ltr/pooled/redump.py, config r50h20); bench/ltr/pooled/REDUMP_LOCK.json table_sha256" )
TITLE_NOTE = ( "bench/learned/pipeline.py train --table title, 325 depth-3 trees (LambdaMART, lr 0.1, min leaf 50; 350 fitted, cut on dev-A) "
               "on the same re-dump as the refit with a 31st column, title_cover, read from ifm_title.py's side files (a missing value goes "
               "right at every split); bench/ltr/pooled/TITLE_LOCK.json table_sha256" )
NOTES = { "68c6757e03bb12618c92d0d2341936fed70fa61e354f870aaa80bf0451c63735": TRAIN_NOTE,
          "c58d88215fd133495d801bfe3976e18e500143f986f746086f31712248611c88": REFIT_NOTE,
          "e2499daa8168376f18049458f1d4221d4a26146c66b76652f1a75037ae1374ee": TITLE_NOTE }


def fail( why ):
    sys.exit( f"gen_header.py: {sys.argv[1]}: {why}" )


def counts_fit( v ):
    """the count line F S IF IW T N L is in range and exactly T + 4N + L integers follow it"""
    F, S, IF, IW, T, N, L = v[:7]
    return MIN_FEATURES <= F <= len( FEATURE_NAMES ) and 0 <= S <= MAX_LEAF_SHIFT and 0 <= IF < F and 0 <= T <= MAX_TREES and 0 <= N <= MAX_NODES \
        and 0 <= L <= MAX_NODES + MAX_TREES and len( v ) == 7 + T + 4 * N + L


def check_depth( roots, left, right, N, L ):
    """every tree reaches its leaves within MAX_DEPTH steps, through children that exist"""
    for r in roots:
        stack = [ ( r, 0 ) ]
        while stack:
            k, d = stack.pop()
            if k < 0 and -1 - k >= L:
                fail( f"a child names leaf {-1 - k} of {L}" )
            if k >= 0 and ( k >= N or d >= MAX_DEPTH ):
                fail( f"node {k} is past the node table or deeper than {MAX_DEPTH}" )
            if k >= 0:
                stack += [ ( left[k], d + 1 ), ( right[k], d + 1 ) ]


def parse( text ):
    head, _, rest = text.partition( "\n" )
    if head != SCHEMA:
        fail( f"first line is not {SCHEMA}" )
    try:
        v = [ int( t ) for t in rest.split() ]
    except ValueError:
        fail( "a token is not an integer" )
    if len( v ) < 7 or not counts_fit( v ):
        fail( f"the count line is short or out of range, or the wrong number of integers follow it ({len( v )} integers)" )
    F, S, IF, IW, T, N, L = v[:7]
    roots = v[7:7 + T]
    nodes = v[7 + T:7 + T + 4 * N]
    feat, thr, left, right = nodes[0::4], nodes[1::4], nodes[2::4], nodes[3::4]
    leaves = v[7 + T + 4 * N:]
    i32 = lambda x: -( 2**31 - 1 ) <= x <= 2**31 - 1
    if not all( map( i32, roots + left + right ) ) or not all( 0 <= f < F for f in feat ) or not all( 0 <= t < 2**32 for t in thr ):
        fail( "a node field is out of range" )
    if not all( -2**63 <= x < 2**63 for x in leaves + [ IW ] ):
        fail( "a leaf or the start weight does not fit int64" )
    check_depth( roots, left, right, N, L )
    return dict( nfeat=F, shift=S, init_feature=IF, init_weight=IW, roots=roots, feat=feat, thr=thr, left=left, right=right, leaves=leaves )


def arr( name, typ, vals, per=16 ):
    fmt = ( lambda x: f"0x{x:08x}u" ) if typ == "std::uint32_t" else str
    out = [ f"inline constexpr std::array<{typ}, {len( vals )}> {name} = {{" ]
    for i in range( 0, len( vals ), per ):
        out.append( "    " + ", ".join( fmt( x ) for x in vals[i:i + per] ) + "," )
    out.append( "};" )
    return "\n".join( out )


raw = open( sys.argv[1], "rb" ).read()
m = parse( raw.decode( "ascii" ) )
sha = hashlib.sha256( raw ).hexdigest()
digest = sha[:16]
TRAIN_NOTE = NOTES.get( sha, f"no training note is recorded for this table (sha256 {digest}); bench/stage2/gen_header.py NOTES names the known ones" )
training = "\n".join( "// " + line for line in textwrap.wrap( f"Training: {TRAIN_NOTE}.", 136, break_on_hyphens=False ) )
# the training note as one string_view of adjacent literals (--explain-model prints it), wrapped at the source's column budget
note_lit = "\n".join( f'    "{part}"' for part in textwrap.wrap( f"{TRAIN_NOTE}.", 120, break_on_hyphens=False, drop_whitespace=False ) )
NAMES = FEATURE_NAMES[:m["nfeat"]]   # the features this table reads
names = "\n".join( "    " + ", ".join( f'"{n}"' for n in NAMES[i:i + 8] ) + "," for i in range( 0, len( NAMES ), 8 ) )
hdr = f'''#pragma once
// GENERATED by bench/stage2/gen_header.py from {os.path.basename( sys.argv[1] )} sha256:{digest} — do not edit by hand.
// The learned stage-2 table (forstage2learn.h, stage2CompiledTrees): {len( m["roots"] )} regression trees, {len( m["feat"] )} nodes, {len( m["leaves"] )} leaves, on the
// stage-2 feature vector (kStage2FeatNames, {len( NAMES )} features; this table reads them by index).
{training}
// A node is (feature, threshold): go to kStage2Left when the feature value is <= the float32 whose bit pattern is the threshold, else
// kStage2Right; a negative child -1-L is leaf L. The start is llround( f[kStage2InitFeature] * kStage2InitWeightFixed ); leaves are int64
// fixed point (value * 2^kStage2LeafShift), summed in int64 in tree order.
#include <array>
#include <cstdint>
#include <string_view>

namespace rw::stage2model
{{
inline constexpr std::uint32_t kStage2FeatureCountTrained = {len( NAMES )};
inline constexpr std::array<std::string_view, {len( NAMES )}> kStage2FeatNamesTrained = {{
{names}
}};
inline constexpr std::uint32_t kStage2HeadRowsTrained = {HEAD_ROWS};   // the neighbourhood the training dumps were taken with
inline constexpr std::uint32_t kStage2TopFilesTrained = {TOP_FILES};
inline constexpr std::uint32_t kStage2LeafShift = {m["shift"]};
inline constexpr std::uint32_t kStage2TreeCount = {len( m["roots"] )};
inline constexpr std::string_view kStage2ModelDigest = "{digest}";
inline constexpr std::string_view kStage2TrainingNote =   // how the table was trained (--explain-model prints it)
{note_lit};
inline constexpr std::uint32_t kStage2InitFeature = {m["init_feature"]};
inline constexpr std::int64_t kStage2InitWeightFixed = {m["init_weight"]};
{arr( "kStage2Root", "std::int32_t", m["roots"] )}
{arr( "kStage2Feature", "std::uint8_t", m["feat"], 32 )}
{arr( "kStage2Threshold", "std::uint32_t", m["thr"], 8 )}
{arr( "kStage2Left", "std::int32_t", m["left"] )}
{arr( "kStage2Right", "std::int32_t", m["right"] )}
{arr( "kStage2Leaf", "std::int64_t", m["leaves"], 10 )}
}} // namespace rw::stage2model
'''
open( sys.argv[2], "w" ).write( hdr )
print( f"wrote {sys.argv[2]}: {len( m['roots'] )} trees, {len( m['feat'] )} nodes, {len( m['leaves'] )} leaves, digest {digest}" )
