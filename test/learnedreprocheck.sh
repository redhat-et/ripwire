#!/usr/bin/env bash
# learnedreprocheck.sh — the learned tables' reproducibility package (bench/learned/) still reproduces what it claims.
#
# bench/learned/pipeline.py is the one driver for training ripwire's learned tree tables (bench/ltr, bench/stage2, bench/given when the
# branch has it); bench/learned/eval/compare.py is the scorer every published number of those tables went through. Neither needs data or
# the binary for the checks here. ARMS
#   (v)  verify: `pipeline.py verify` exits 0 and says "all hashes match" — every committed model regenerates its src/*_gen.h byte for byte
#        through its gen_header.py, every model's sha256 is its DATA_LOCK.json value, every bench/learned/sets/ reference file has the
#        sha256 SETS.json records, fresh3 is a commitment only, and bench/locbench/run_locbench.py is the frozen harness the worker imports
#        The compiled defaults (2026-12-18): src/ltrmodel_gen.h is regenerated from bench/ltr/pooled/model_pooled.json (LTR_FROZEN.json's
#        frozen candidate) and src/stage2model_gen.h from bench/stage2/model_pooled_title.txt (TITLE_LOCK.json's table, the refit with
#        title_cover as column 31), each of those tables' sha256 is its lock's, and model.json / model.txt still match their own
#        DATA_LOCK.json as opt-ins
#   (t)  TAMPER: the check is not vacuous — a copy of the compiled stage-2 table (bench/stage2/model_pooled_title.txt) with ONE leaf changed
#        makes `pipeline.py header --table stage2 --model <copy>` print MISMATCH against the committed header and exit 1
#   (s)  SCORER SMOKE: compare.py on a 3-issue, 2-repo fixture prints the hand-computed fn@10 / file@1 rows (LocAgent-exact: all
#        min(k, |gold|) gold functions in the de-duplicated top k; Class.__init__ folds into the class; canon `path::C::g` is `C.g`)
#   (l)  ONE SCORER: bench/ltr/lbscore.py score_sidecar (the offline twin the trainers and the replay import) agrees with compare.py's own
#        score() on every fixture issue and metric
#   (m)  MULTILANG: the multi-language miner's test-file rule, its pinned repo split, and its outermost-span gold through the binary ($1;
#        that sub-arm prints SKIP when no binary is given)
#   (p)  POOLED: `pipeline.py pooled` says bench/stage2/model_pooled.txt is bench/stage2/pooled/DATA_LOCK.json's table and passes
#        gen_header.py's loader checks; a copy with ONE leaf changed says MISMATCH and exits 1
#   (r)  POOLED RETRAIN (opt-in: RIPWIRE_POOLED_REPRO=1 with the data variables of bench/learned/TRAINING.md "Pooled multi-language retrain"
#        set; SKIP otherwise; about 15 min and 1.3 GB of temp):
#        `pipeline.py train --table pooled --work <empty dir>` rebuilds the instance caches and spans from the raw dumps, finds every input
#        digest of the lock, and writes a table whose sha256 is the lock's
#   (q)  REFIT: `pipeline.py refit` says bench/stage2/model_pooled_refit.txt (the stage-2 table refit on the combined re-dump) is
#        bench/ltr/pooled/REDUMP_LOCK.json's table and passes gen_header.py's loader checks; a copy with ONE leaf changed says MISMATCH, rc 1.
#        (q3, opt-in: RIPWIRE_REDUMP_REPRO=1 with RIPWIRE_REDUMP_OUT / RIPWIRE_REDUMP_BIN = redump.py's --out and the run's binary dir, and
#        the data variables of bench/learned/TRAINING.md; about 30 min) `pipeline.py train --table refit --work <empty dir>` finds every
#        input digest of the lock and writes a table whose sha256 is the lock's
#   (u)  TITLE: `pipeline.py title` says bench/stage2/model_pooled_title.txt (the compiled default: the refit plus title_cover, column 31) is
#        bench/ltr/pooled/TITLE_LOCK.json's table, 31 columns, and passes gen_header.py's loader checks; the lock names the two side files
#        title_cover was read from and the same re-dump inputs as REDUMP_LOCK.json; a copy with ONE leaf changed says MISMATCH, rc 1.
#        (u3, opt-in: RIPWIRE_TITLE_REPRO=1 with q3's variables and IFM_WORK = the side files' directory) `pipeline.py train --table title`
#        finds every input digest of the lock, the side files included, and writes a table whose sha256 is the lock's
#   (h)  HELD-OUT SETS LIVE OUTSIDE THE REPO: no held-out question set's ids are committed. (h1) bench/learned/sets/ holds no file of a
#        set SETS.json marks spent (fresh253, fresh2) and no fresh*.tsv; their sha256 stays pinned in SETS.json (a hash is not an id).
#        (h2) with RIPWIRE_SETS_DIR an empty directory, `pipeline.py verify` exits 0, says each held-out file is unavailable and that its
#        check was SKIPPED, and never prints OK for one; (h3) with a planted wrong fresh2.tsv there it says MISMATCH and exits 1 (the hash
#        is still checked when the file is present); (h4) `pipeline.py ids --set fresh2` refuses, naming RIPWIRE_SETS_DIR. (h5, when the
#        caller's RIPWIRE_SETS_DIR holds the real files) verify says OK for both.
#   (x)  CROSS-CONFIG: bench/stage2/pooled/xconfig.py on a 2-language, 4-repo fixture of screen.py --inst files prints the hand-computed
#        absolute macro objective (A 25.00, B 75.00, B - A +50.00) and, since every draw of a one-instance-per-repo language whose
#        instances all agree gives the same mean, the degenerate interval [+50.00, +50.00]; swapping the sides negates it
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
# The ripwire binary is $1 by the suite's convention, else RIPWIRE_BIN (how regression.sh and binoverridecheck pass it), else build/ripwire;
# only arms (m3)/(m4) use it (the rest is pure Python over committed files)
echo "learnedreprocheck: ROOT=$ROOT"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
command -v python3 >/dev/null 2>&1 || { echo "python3 required"; exit 2; }
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
export HOME="$TMP/home"; mkdir -p "$HOME"
export PYTHONDONTWRITEBYTECODE=1
L="$ROOT/bench/learned"

# (v)
out="$( python3 "$L/pipeline.py" verify 2>&1 )"; rc=$?
if [ "$rc" -eq 0 ] && printf '%s\n' "$out" | grep -q '^# verify: all hashes match$' \
    && printf '%s\n' "$out" | grep -q 'stage2 header src/stage2model_gen.h regenerated from bench/stage2/model_pooled_title.txt.*OK$' \
    && printf '%s\n' "$out" | grep -q 'ltr header src/ltrmodel_gen.h regenerated from bench/ltr/pooled/model_pooled.json.*OK$' \
    && printf '%s\n' "$out" | grep -q 'stage2 compiled table bench/stage2/model_pooled_title.txt sha256 vs bench/ltr/pooled/TITLE_LOCK.json.*OK$' \
    && printf '%s\n' "$out" | grep -q 'ltr compiled table bench/ltr/pooled/model_pooled.json sha256 vs bench/ltr/pooled/LTR_FROZEN.json.*OK$'; then
    ok "(v) pipeline.py verify: $( printf '%s\n' "$out" | grep -c ' OK$' ) hashes match (headers, models, sets, harness)"
else
    no "(v) pipeline.py verify rc=$rc:"; printf '%s\n' "$out" | sed 's/^/        /'
fi

# (t)
python3 - "$ROOT/bench/stage2/model_pooled_title.txt" "$TMP/model_t.txt" <<'EOF'
import sys
L = open( sys.argv[1] ).read().split( "\n" )
F, S, IF, IW, T, N, NL = map( int, L[1].split() )
leaves = L[3 + N].split(); leaves[0] = str( int( leaves[0] ) + 1 ); L[3 + N] = " ".join( leaves )
open( sys.argv[2], "w" ).write( "\n".join( L ) )
EOF
out="$( python3 "$L/pipeline.py" header --table stage2 --model "$TMP/model_t.txt" 2>&1 )"; rc=$?
if [ "$rc" -eq 1 ] && printf '%s\n' "$out" | grep -q 'MISMATCH$'; then
    ok "(t) one changed leaf: header check says MISMATCH, rc=1"
else
    no "(t) a tampered model was not caught (rc=$rc):"; printf '%s\n' "$out" | sed 's/^/        /'
fi

# (s) fixture: i1 needs a.py:f and d.py:C.g (two gold files: compare.py's multi-file rows need at least one such issue, or its bootstrap
#     has no draw and it stops with IndexError — the research scorer's behaviour, kept); i2 needs b.py:h; i3 (other repo) needs c.py:k
python3 - "$TMP" <<'EOF'
import json, os, sys
d = sys.argv[1]
rows = [ dict( instance_id="o__a-1", repo="o/a", edit_functions=[ "a.py:f", "d.py:C.g" ] ),
         dict( instance_id="o__a-2", repo="o/a", edit_functions=[ "b.py:h" ] ),
         dict( instance_id="o__b-3", repo="o/b", edit_functions=[ "c.py:k" ] ) ]
json.dump( rows, open( os.path.join( d, "rows.json" ), "w" ) )
open( os.path.join( d, "ids.txt" ), "w" ).write( "".join( r["instance_id"] + "\n" for r in rows ) )
pad = [ ( "x.py", f"z{n}", f"x.py::z{n}" ) for n in range( 12 ) ]
def arm( top, fr ): return dict( top=top, primary_file_ranks=fr, all_gold_func_ranks=[] )
base = { "o__a-1": arm( [ ( "a.py", "f", "a.py::f" ) ] + pad, { "a.py": 0, "d.py": None } ),                      # C.g missing: fn@10 miss
         "o__a-2": arm( [ ( "b.py", "h", "b.py::h" ) ] + pad, { "b.py": 0 } ),                      # hit
         "o__b-3": arm( pad, { "c.py": None } ) }                                                   # miss
cand = { "o__a-1": arm( [ ( "a.py", "f", "a.py::f" ), ( "d.py", "g", "d.py::C::g" ) ] + pad, { "a.py": 0, "d.py": 1 } ),   # both: hit
         "o__a-2": arm( pad, { "b.py": None } ),                                                    # lost
         "o__b-3": arm( [ ( "c.py", "k", "c.py::k" ) ] + pad, { "c.py": 0 } ) }                      # hit
gold = { "o__a-1": [ [ "a.py", "f" ], [ "d.py", "C.g" ] ], "o__a-2": [ [ "b.py", "h" ] ], "o__b-3": [ [ "c.py", "k" ] ] }
for name, S in ( ( "base", base ), ( "cand", cand ) ):
    side = { i: dict( gold_funcs=gold[i], arms=[ S[i] ] ) for i in S }
    run = dict( instances=[ dict( instance_id=i, arms=dict( **{ "for": dict( file_worst=( 0 if S[i]["primary_file_ranks"].get( next( iter( S[i]["primary_file_ranks"] ) ) ) == 0 else None ) ) } ) ) for i in S ] )
    json.dump( side, open( os.path.join( d, name + "_sidecar.json" ), "w" ) ); json.dump( run, open( os.path.join( d, name + ".json" ), "w" ) )
EOF
out="$( COMPARE_ROWS="$TMP/rows.json" COMPARE_TUNE_IDS="$TMP/ids.txt" COMPARE_TUNE_LABEL=FIX python3 "$L/eval/compare.py" "$TMP/base" "$TMP/cand" "$TMP/ids.txt" 2>&1 )"; rc=$?
want_fn='| fn@10 | 3 | 33.3% | 66.7% | +33.33 |'
want_f1='| file@1 | 3 | 66.7% | 66.7% | +0.00 |'
want_mf='| multi-file all@10 | 1 | 0.0% | 100.0% | +100.00 |'
if [ "$rc" -eq 0 ] && printf '%s\n' "$out" | grep -qF "$want_fn" && printf '%s\n' "$out" | grep -F "$want_fn" | grep -q '+2/-1 |$' \
    && printf '%s\n' "$out" | grep -qF "$want_f1" && printf '%s\n' "$out" | grep -qF "$want_mf" && printf '%s\n' "$out" | grep -q '^FIX: n=3 instances, 2 repos'; then
    ok "(s) compare.py on the fixture: fn@10 33.3% -> 66.7% (+2/-1), file@1 66.7% both, multi-file all@10 0 -> 100% (n=1), 3 issues / 2 repos"
else
    no "(s) compare.py fixture output (rc=$rc):"; printf '%s\n' "$out" | sed 's/^/        /'
fi

# (l)
out="$( COMPARE_ROWS="$TMP/rows.json" python3 - "$TMP" "$L/eval" "$ROOT/bench/ltr" <<'EOF' 2>&1
import ast, json, os, sys
d, ev, ltr = sys.argv[1:4]
sys.path.insert( 0, ltr ); import lbscore
lbscore.ROWS = os.path.join( d, "rows.json" )
# score() in compare.py calls bench/learned/benchkit.py gold_lists by name (its own import), so the extracted functions get it too; the gold
# canon is then one copy for both scorers, and this arm still compares everything score() builds from it
ns = { "row_by": { r["instance_id"]: r for r in json.load( open( os.path.join( d, "rows.json" ) ) ) }, "gold_lists": lbscore.gold_lists }
for node in ast.parse( open( os.path.join( ev, "compare.py" ) ).read() ).body:
    if isinstance( node, ast.FunctionDef ) and node.name in ( "qual", "la_hit", "score" ):
        exec( compile( ast.Module( body=[ node ], type_ignores=[] ), "compare.py", "exec" ), ns )
bad = n = 0
for name in ( "base", "cand" ):
    side = json.load( open( os.path.join( d, name + "_sidecar.json" ) ) )
    inst = { i["instance_id"]: i for i in json.load( open( os.path.join( d, name + ".json" ) ) )["instances"] }
    for iid in side:
        a = lbscore.score_sidecar( iid, side[iid] ); b = ns["score"]( iid, inst, side )
        for m in ( "file@1", "file@5", "file@10", "fn@5", "fn@10", "module@5", "module@10" ):
            n += 1; bad += bool( a[m] ) != bool( b[m] )
print( f"{n} {bad}" )
EOF
)"
if [ "$out" = "42 0" ]; then
    ok "(l) lbscore.score_sidecar == compare.py score() on 42 of 42 (issue, run, metric) cells"
else
    no "(l) lbscore vs compare.py: '$out' (want '42 0')"
fi

# (m) the multi-language miner's rules (bench/learned/multilang): (m1) the test-file rule on every ecosystem's conventions; (m2) the
#     repo-disjoint split is the salted whole-integer rule, pinned on two names; (m3) gold = the OUTERMOST fn/method span of ripwire's own
#     index around each changed base line, through the binary ($1): a line inside an anonymous class's method maps to the enclosing
#     method, an inserted method maps to nothing, and the edited overload is told from its twin by its span line
out="$( python3 - "$L/multilang" <<'EOF' 2>&1
import sys
sys.path.insert( 0, sys.argv[1] )
import ml_common as M
want = { "src/main/java/a/FooTest.java": True, "src/main/java/a/Foo.java": False, "web/x.spec.ts": True, "lib/a.test.js": True,
         "pkg/a_test.go": True, "pkg/a.go": False, "spec/foo_spec.rb": True, "Foo.Tests/Bar.cs": True, "src/Foo/Bar.cs": False,
         "__tests__/a.js": True, "src/latest/x.ts": False, "crates/x/tests/a.rs": True, "src/contest.c": False, "testdata/x.go": True }
bad = [ p for p, t in want.items() if M.is_test_file( p ) != t ]
print( "m1", len( want ), bad )
print( "m2", M.split_of( "octo/demo" ), M.split_of( "Octo/Demo" ), M.split_of( "acme/widgets" ) )
EOF
)"
if printf '%s\n' "$out" | grep -qx "m1 14 \[\]" && printf '%s\n' "$out" | grep -qx "m2 tune tune devA"; then
    ok "(m1) test-file rule right on 14 paths across 8 ecosystems; (m2) split rule pinned (case-blind)"
else
    no "(m1/m2) multilang rules:"; printf '%s\n' "$out" | sed 's/^/        /'
fi
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"   # $1, else RIPWIRE_BIN (regression.sh and binoverridecheck pass the binary that way), else the dev build
if [ -n "$BIN" ] && [ -x "$BIN" ]; then . "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" learnedreprocheck; fi   # a binary that cannot run fails every arm: stop before them
if [ -n "$BIN" ] && [ -x "$BIN" ]; then
    FX="$TMP/mlfx"; mkdir -p "$FX/src"
    printf '%s\n' 'package p;' '' 'class A {' '    int f(int x) {' '        Runnable r = new Runnable() {' '            public void run() {' \
        '                System.out.println(x);' '            }' '        };' '        return x;' '    }' '' '    int g() {' '        return 1;' '    }' '' \
        '    int g(int y) {' '        return y;' '    }' '}' > "$FX/src/A.java"
    {   printf '%s\n' 'package p;' '' 'class B {'      # (m4) 18 overloads of k: one --defs name binding 18 rows, past the default 16-row window
        for t in int long short byte char float double boolean String Object Integer Long Short Byte Character Float Double Boolean; do
            printf '%s\n' "    int k($t a) {" '        return 1;' '    }'
        done
        printf '%s\n' '}'; } > "$FX/src/B.java"
    out="$( python3 - "$L/multilang" "$BIN" "$FX" <<'EOF' 2>&1
import os, sys
sys.path.insert( 0, sys.argv[1] )
import spangold as SG, ml_dump as D
B, T = sys.argv[2], sys.argv[3]
env = { k: v for k, v in os.environ.items() if not k.startswith( "RIPWIRE_" ) }; env["TMPDIR"] = T + "/"
r = SG.sh( [ B, T, "--index-out=" + T + "/idx", "--top-k=1", "--no-cache" ], env=env )
rows, _, _ = D.run_for( B, T, T + "/idx.rich.ripwirecache", "print value of x", env, "1000000000" )
patch = "".join( l + "\n" for l in [ "diff --git a/src/A.java b/src/A.java", "--- a/src/A.java", "+++ b/src/A.java", "@@ -7 +7 @@",
    "-                System.out.println(x);", "+                System.out.println(x + 1);", "@@ -15,0 +16,4 @@", "+", "+    int h() {",
    "+        return 2;", "+    }", "@@ -18 +22 @@", "-        return y;", "+        return y + 1;" ] )
g, st, spans = SG.gold_functions( B, T, T + "/idx.rich.ripwirecache", [ x[:5] for x in rows ], [ "src/A.java" ], SG.changed_lines( patch ), env )
print( spans, st.get( "insert_outside_fn" ) )
patch = "".join( l + "\n" for l in [ "diff --git a/src/B.java b/src/B.java", "--- a/src/B.java", "+++ b/src/B.java", "@@ -56 +56 @@",
    "-        return 1;", "+        return 2;" ] )
g, st, spans = SG.gold_functions( B, T, T + "/idx.rich.ripwirecache", [ x[:5] for x in rows ], [ "src/B.java" ], SG.changed_lines( patch ), env )
print( spans, st.get( "w16_gold_differs" ), st.get( "w16_rows_cut", 0 ) > 0 )
EOF
)"
    if [ "$( printf '%s\n' "$out" | sed -n 1p )" = "[('src/A.java', 'f', 4, 4, 11), ('src/A.java', 'g', 17, 17, 19)] 1" ]; then
        ok "(m3) outermost-span gold through the binary: f (not the nested run), g at line 17 (not its twin at 13), the inserted h is no gold"
    else
        no "(m3) spangold on the Java fixture:"; printf '%s\n' "$out" | sed 's/^/        /'
    fi
    if [ "$( printf '%s\n' "$out" | sed -n 2p )" = "[('src/B.java', 'k', 55, 55, 57)] 1 True" ]; then
        ok "(m4) the 18th overload of k is gold: --defs is read past its default 16-row window (which would have lost it)"
    else
        no "(m4) spangold past the --defs window:"; printf '%s\n' "$out" | sed 's/^/        /'
    fi
else
    echo "  SKIP  (m3) no ripwire binary at $BIN (\$1, RIPWIRE_BIN or build/ripwire): the outermost-span gold check did not run"
fi

# (p) the pooled table (opt-in, bench/stage2/model_pooled.txt): its lock, and the check is not vacuous
out="$( python3 "$L/pipeline.py" pooled 2>&1 )"; rc=$?
if [ "$rc" -eq 0 ] && printf '%s\n' "$out" | grep -q 'model_pooled.txt sha256 vs pooled/DATA_LOCK.json.* OK$' \
    && printf '%s\n' "$out" | grep -q "passes gen_header.py's loader checks.* OK$"; then
    ok "(p1) pipeline.py pooled: model_pooled.txt is its lock's table and loads"
else
    no "(p1) pipeline.py pooled rc=$rc:"; printf '%s\n' "$out" | sed 's/^/        /'
fi
python3 - "$ROOT/bench/stage2/model_pooled.txt" "$TMP/pooled_t.txt" <<'EOF2'
import sys
L = open( sys.argv[1] ).read().split( "\n" )
F, S, IF, IW, T, N, NL = map( int, L[1].split() )
leaves = L[3 + N].split(); leaves[0] = str( int( leaves[0] ) + 1 ); L[3 + N] = " ".join( leaves )
open( sys.argv[2], "w" ).write( "\n".join( L ) )
EOF2
out="$( python3 "$L/pipeline.py" pooled --model "$TMP/pooled_t.txt" 2>&1 )"; rc=$?
if [ "$rc" -eq 1 ] && printf '%s\n' "$out" | grep -q 'MISMATCH$'; then
    ok "(p2) one changed leaf of the pooled table: MISMATCH, rc=1"
else
    no "(p2) a tampered pooled table was not caught (rc=$rc):"; printf '%s\n' "$out" | sed 's/^/        /'
fi

# (r) retrain the pooled table from its locked inputs (opt-in: the inputs live outside the repository)
if [ "${RIPWIRE_POOLED_REPRO:-0}" = "1" ]; then
    out="$( python3 "$L/pipeline.py" train --table pooled --out "$TMP/pooled" --work "$TMP/pooled_work" 2>&1 )"; rc=$?
    if [ "$rc" -eq 0 ] && printf '%s\n' "$out" | grep -q 'pooled table .* OK$' && ! printf '%s\n' "$out" | grep -q 'MISMATCH$'; then
        ok "(r) pipeline.py train --table pooled: $( printf '%s\n' "$out" | grep -c ' OK$' ) input digests and the table match the lock"
    else
        no "(r) the pooled retrain did not reproduce its lock (rc=$rc):"; printf '%s\n' "$out" | grep -E 'MISMATCH|error|Error' | sed 's/^/        /'
    fi
else
    echo "  SKIP  (r) RIPWIRE_POOLED_REPRO unset: the pooled retrain from locked inputs did not run"
fi

# (q) the stage-2 table refit on the combined re-dump: its lock, the check is not vacuous, and (opt-in) its rebuild
out="$( python3 "$L/pipeline.py" refit 2>&1 )"; rc=$?
if [ "$rc" -eq 0 ] && printf '%s\n' "$out" | grep -q 'model_pooled_refit.txt sha256 vs ltr/pooled/REDUMP_LOCK.json.* OK$' \
    && printf '%s\n' "$out" | grep -q "model_pooled_refit.txt passes gen_header.py's loader checks.* OK$"; then
    ok "(q1) pipeline.py refit: model_pooled_refit.txt is its lock's table and loads"
else
    no "(q1) pipeline.py refit rc=$rc:"; printf '%s\n' "$out" | sed 's/^/        /'
fi
python3 - "$ROOT/bench/stage2/model_pooled_refit.txt" "$TMP/refit_t.txt" <<'EOF4'
import sys
L = open( sys.argv[1] ).read().split( "\n" )
F, S, IF, IW, T, N, NL = map( int, L[1].split() )
leaves = L[3 + N].split(); leaves[0] = str( int( leaves[0] ) + 1 ); L[3 + N] = " ".join( leaves )
open( sys.argv[2], "w" ).write( "\n".join( L ) )
EOF4
out="$( python3 "$L/pipeline.py" refit --model "$TMP/refit_t.txt" 2>&1 )"; rc=$?
if [ "$rc" -eq 1 ] && printf '%s\n' "$out" | grep -q 'MISMATCH$'; then
    ok "(q2) one changed leaf of the refit table: MISMATCH, rc=1"
else
    no "(q2) a tampered refit table was not caught (rc=$rc):"; printf '%s\n' "$out" | sed 's/^/        /'
fi
if [ "${RIPWIRE_REDUMP_REPRO:-0}" = "1" ]; then
    out="$( python3 "$L/pipeline.py" train --table refit --out "$TMP/refit" --work "$TMP/refit_work" --redump-out "${RIPWIRE_REDUMP_OUT:-}" \
        --redump-bin "${RIPWIRE_REDUMP_BIN:-}" 2>&1 )"; rc=$?
    if [ "$rc" -eq 0 ] && printf '%s\n' "$out" | grep -q 'refit table .* OK$' && ! printf '%s\n' "$out" | grep -q 'MISMATCH$'; then
        ok "(q3) pipeline.py train --table refit: $( printf '%s\n' "$out" | grep -c ' OK$' ) input digests and the table match the lock"
    else
        no "(q3) the refit did not reproduce its lock (rc=$rc):"; printf '%s\n' "$out" | grep -E 'MISMATCH|error|Error' | sed 's/^/        /'
    fi
else
    echo "  SKIP  (q3) RIPWIRE_REDUMP_REPRO unset: the refit from the locked re-dump did not run"
fi

# (u) the compiled default: the refit with title_cover (column 31) — its lock, the side files it names, the check is not vacuous, and
#     (opt-in) its rebuild
out="$( python3 "$L/pipeline.py" title 2>&1 )"; rc=$?
u1="$( python3 - "$ROOT/bench/ltr/pooled/TITLE_LOCK.json" "$ROOT/bench/ltr/pooled/REDUMP_LOCK.json" "$ROOT/bench/stage2/model_pooled_title.txt" <<'EOF5'
import json, sys
t, r = json.load( open( sys.argv[1] ) ), json.load( open( sys.argv[2] ) )
F = int( open( sys.argv[3] ).read().split( "\n" )[1].split()[0] )
bad = []
if F != 31 or t["features"][-1] != "title_cover" or t["features"][:30] != r["features"]: bad.append( "columns: F=%d, last %s" % ( F, t["features"][-1] ) )
if t["opts"]["extra"] != [ "title_cover" ]: bad.append( "opts.extra %r" % t["opts"]["extra"] )
if sorted( t["inputs"].get( "side", {} ) ) != [ "title_cover_side_devA.tsv.gz", "title_cover_side_tune.tsv.gz" ]: bad.append( "side files %r" % t["inputs"].get( "side" ) )
if t["inputs"]["sets"] != r["inputs"]["sets"] or t["inputs"]["binary"] != r["inputs"]["binary"]: bad.append( "re-dump inputs differ from REDUMP_LOCK.json's" )
print( "ok" if not bad else "; ".join( bad ) )
EOF5
)"
if [ "$rc" -eq 0 ] && [ "$u1" = ok ] && printf '%s\n' "$out" | grep -q 'model_pooled_title.txt sha256 vs ltr/pooled/TITLE_LOCK.json.* OK$' \
    && printf '%s\n' "$out" | grep -q "model_pooled_title.txt passes gen_header.py's loader checks.* OK$"; then
    ok "(u1) pipeline.py title: model_pooled_title.txt is its lock's table (31 columns, the side files named, REDUMP_LOCK's re-dump) and loads"
else
    no "(u1) pipeline.py title rc=$rc, lock: $u1"; printf '%s\n' "$out" | sed 's/^/        /'
fi
python3 - "$ROOT/bench/stage2/model_pooled_title.txt" "$TMP/title_t.txt" <<'EOF6'
import sys
L = open( sys.argv[1] ).read().split( "\n" )
F, S, IF, IW, T, N, NL = map( int, L[1].split() )
leaves = L[3 + N].split(); leaves[0] = str( int( leaves[0] ) + 1 ); L[3 + N] = " ".join( leaves )
open( sys.argv[2], "w" ).write( "\n".join( L ) )
EOF6
out="$( python3 "$L/pipeline.py" title --model "$TMP/title_t.txt" 2>&1 )"; rc=$?
if [ "$rc" -eq 1 ] && printf '%s\n' "$out" | grep -q 'MISMATCH$'; then
    ok "(u2) one changed leaf of the title table: MISMATCH, rc=1"
else
    no "(u2) a tampered title table was not caught (rc=$rc):"; printf '%s\n' "$out" | sed 's/^/        /'
fi
if [ "${RIPWIRE_TITLE_REPRO:-0}" = "1" ]; then
    out="$( python3 "$L/pipeline.py" train --table title --out "$TMP/title" --work "$TMP/title_work" --redump-out "${RIPWIRE_REDUMP_OUT:-}" \
        --redump-bin "${RIPWIRE_REDUMP_BIN:-}" --side "${IFM_WORK:-}" 2>&1 )"; rc=$?
    if [ "$rc" -eq 0 ] && printf '%s\n' "$out" | grep -q 'title table .* OK$' && ! printf '%s\n' "$out" | grep -q 'MISMATCH$'; then
        ok "(u3) pipeline.py train --table title: $( printf '%s\n' "$out" | grep -c ' OK$' ) input digests and the table match the lock"
    else
        no "(u3) the title table did not reproduce its lock (rc=$rc):"; printf '%s\n' "$out" | grep -E 'MISMATCH|error|Error' | sed 's/^/        /'
    fi
else
    echo "  SKIP  (u3) RIPWIRE_TITLE_REPRO unset: the title table's refit from the locked re-dump did not run"
fi

# (h) held-out question sets live outside the repo, pinned by hash only
SETS_REPO="$ROOT/bench/learned/sets"
h1="$( python3 - "$SETS_REPO" <<'EOF7'
import json, os, sys, glob
d = sys.argv[1]; S = json.load( open( os.path.join( d, "SETS.json" ) ) )
held = sorted( v["file"] for v in S.values() if isinstance( v, dict ) and v.get( "status" ) == "spent" and "file" in v )
bad = [ f for f in held if os.path.exists( os.path.join( d, f ) ) ] + [ os.path.basename( f ) for f in glob.glob( os.path.join( d, "fresh*" ) ) ]
pinned = all( len( S[k].get( "tsv_sha256", "" ) ) == 64 for k in ( "fresh253", "fresh2" ) )
print( "ok " + ",".join( held ) if held and not bad and pinned else "bad: committed %r, pinned=%s, held=%r" % ( sorted( set( bad ) ), pinned, held ) )
EOF7
)"
case "$h1" in "ok "*) ok "(h1) bench/learned/sets/ holds no held-out set file (${h1#ok }); SETS.json pins their sha256" ;; *) no "(h1) $h1" ;; esac
mkdir -p "$TMP/sets_empty" "$TMP/sets_bad"
out="$( RIPWIRE_SETS_DIR="$TMP/sets_empty" python3 "$L/pipeline.py" verify 2>&1 )"; rc=$?
if [ "$rc" -eq 0 ] && printf '%s\n' "$out" | grep -q '^# verify: all hashes match$' \
    && printf '%s\n' "$out" | grep '^# verify: SKIPPED ' | grep -q 'fresh2\.tsv' && printf '%s\n' "$out" | grep '^# verify: SKIPPED ' | grep -q 'fresh253\.tsv' \
    && [ "$( printf '%s\n' "$out" | grep -c 'sets/fresh[0-9]*.tsv: held-out, not in the repo; unavailable at ' )" = 2 ] \
    && ! printf '%s\n' "$out" | grep -q 'sets/fresh.*OK$'; then
    ok "(h2) held-out files absent: verify exits 0 and discloses both checks as SKIPPED (no OK for either)"
else
    no "(h2) rc=$rc:"; printf '%s\n' "$out" | grep -E 'fresh|verify:' | sed 's/^/        /'
fi
printf 'instance_id\trepo\nplanted\tx/y\n' >"$TMP/sets_bad/fresh2.tsv"
out="$( RIPWIRE_SETS_DIR="$TMP/sets_bad" python3 "$L/pipeline.py" verify 2>&1 )"; rc=$?
if [ "$rc" -eq 1 ] && printf '%s\n' "$out" | grep -q 'sets/fresh2.tsv: produced .* MISMATCH$'; then
    ok "(h3) a planted wrong fresh2.tsv in RIPWIRE_SETS_DIR: MISMATCH, rc=1 (the pinned hash is still checked)"
else
    no "(h3) a wrong held-out file was not caught (rc=$rc):"; printf '%s\n' "$out" | grep -E 'fresh|verify:' | sed 's/^/        /'
fi
out="$( RIPWIRE_SETS_DIR="$TMP/sets_empty" python3 "$L/pipeline.py" ids --set fresh2 --out "$TMP/ids_h4" 2>&1 )"; rc=$?
if [ "$rc" -ne 0 ] && printf '%s\n' "$out" | grep -q 'RIPWIRE_SETS_DIR'; then
    ok "(h4) pipeline.py ids --set fresh2 without the file refuses (rc=$rc), naming RIPWIRE_SETS_DIR"
else
    no "(h4) ids --set fresh2 without the file: rc=$rc: $( printf '%s' "$out" | tail -2 )"
fi
if [ -n "${RIPWIRE_SETS_DIR:-}" ] && [ -f "$RIPWIRE_SETS_DIR/fresh2.tsv" ] && [ -f "$RIPWIRE_SETS_DIR/fresh253.tsv" ]; then
    out="$( python3 "$L/pipeline.py" verify 2>&1 )"
    [ "$( printf '%s\n' "$out" | grep -c 'sets/fresh[0-9]*.tsv: produced .* OK$' )" = 2 ] && ok "(h5) RIPWIRE_SETS_DIR holds both held-out files: both OK" \
        || { no "(h5) the held-out files at RIPWIRE_SETS_DIR do not match their pins:"; printf '%s\n' "$out" | grep fresh | sed 's/^/        /'; }
else
    echo "  SKIP  (h5) RIPWIRE_SETS_DIR unset or without fresh2.tsv / fresh253.tsv: the held-out files' own hashes were not checked"
fi

# (x) xconfig.py: two configs' tables on absolute metrics, paired by instance
python3 - "$TMP" <<'EOF3'
import sys, json
T = sys.argv[1]
def m( f5, f10 ): return { "file@10": True, "fn@1": False, "fn@5": f5, "fn@10": f10, "complete@10": f10 }
def side( path, rows ):
    json.dump( dict( redump="x", tables=[ "t.txt" ], inst={ i: dict( lang=l, split="devA", repo=l + "/" + r, off=m( False, False ), **{ "t.txt": v } )
                                                            for i, l, r, v in rows } ), open( path, "w" ) )
# paired: go:1 go:2 rust:1 rust:2 (rust:9 is A's only). A: go fn@10 only = (0 + 1) / 2 = 50, rust 0 -> macro 25.
# B: go both = 100, rust fn@10 only = 50 -> macro 75; B - A = +50 on every draw (each language's instances agree)
side( T + "/A.json", [ ( "go:1", "go", "r1", m( False, True ) ), ( "go:2", "go", "r2", m( False, True ) ),
                       ( "rust:1", "rust", "r3", m( False, False ) ), ( "rust:2", "rust", "r4", m( False, False ) ), ( "rust:9", "rust", "r4", m( True, True ) ) ] )
side( T + "/B.json", [ ( "go:1", "go", "r1", m( True, True ) ), ( "go:2", "go", "r2", m( True, True ) ),
                       ( "rust:1", "rust", "r3", m( False, True ) ), ( "rust:2", "rust", "r4", m( False, True ) ) ] )
EOF3
out="$( cd "$ROOT/bench/stage2/pooled" && python3 xconfig.py "$TMP/A.json:t.txt" "$TMP/B.json:t.txt" 2>&1 )"; rc=$?
rev="$( cd "$ROOT/bench/stage2/pooled" && python3 xconfig.py "$TMP/B.json:t.txt" "$TMP/A.json:t.txt" 2>&1 )"
if ! python3 -c 'import numpy' 2>/dev/null; then
    printf '  SKIP  (x) xconfig.py needs numpy, which this python3 lacks (CI runners); not run here\n'
elif [ "$rc" -eq 0 ] && printf '%s\n' "$out" | grep -q '^# .* 4 paired instances (5 / 4)$' \
    && printf '%s\n' "$out" | grep -qF '| macro | 25.00 | 75.00 | +50.00 [+50.00, +50.00] |' \
    && printf '%s\n' "$rev" | grep -qF '| macro | 75.00 | 25.00 | -50.00 [-50.00, -50.00] |'; then
    ok "(x) xconfig.py: the hand-computed absolute macro (+50.00) on 4 paired fixture instances, and its negation swapped"
else
    no "(x) xconfig.py rc=$rc:"; printf '%s\n%s\n' "$out" "$rev" | sed 's/^/        /'
fi

[ "$fail" -eq 0 ] && echo "learnedreprocheck: PASS" || echo "learnedreprocheck: FAIL"
exit "$fail"
