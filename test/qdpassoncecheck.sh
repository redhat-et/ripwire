#!/usr/bin/env bash
# qdpassoncecheck.sh — QD-PASS-ONCE cost bound: one `--quality-delta` call derives each whole-tree value ONCE.
#
# THE COST (perf/VERB_PERF_AUDIT_1204 finding L1). On a tree whose tracked files match HEAD the identity basis
# (quality.h computeHeadBasis) takes the HEAD snapshot from the working tree's own ingest, computeDelta then judges that
# SAME ingest, and a non-empty ack ledger snapshots it a third time. Six values are pure functions of that ingest and
# each side derived them again: the quality keys, the code-line counts with the move identities, the public surface,
# the raw-body hashes, the defect sites and the coupling facts. quality::Facts (the one object the sides
# already share) keeps the first derivation.
#
# THE ARMS (counts are read off the RIPWIRE_STATS line `ripwire: quality-pass-runs keys=N code_loc=N public_api=N
# body_hash=N defect_sites=N coupling=N macro_ids=N dead_evidence=N`: whole-tree computations this process ran; macro_ids,
# QD-SPEED-2: the register-macro scan the dead set and the dead-code rows both read; dead_evidence, QD-KINDS H8: the dead-kind
# evidence (top-level callees, Drop ids, Python dispatch, value refs) the same two read, built once since QD-KINDS step 2):
#   C1  CLEAN TREE (identity basis): every count == 1. Red before the change (the line is absent; the passes ran twice).
#   K   KILL SWITCH, the reference arm: RIPWIRE_QD_NO_PASS_MEMO=1 runs each side's own derivation (keys, code_loc and
#       public_api == 2: the premise that the counter counts), and its stdout + rc equal C1's byte for byte.
#   U   UNTRACKED FILE (identity basis with a baseline-file mask): stdout + rc equal the kill switch's; the masked
#       defect scan is another value and is not served from the memo (defect_sites == 2), every other count == 1.
#   M   MODIFIED TREE (archived-HEAD basis), second call (HEAD side from the qsnap cache): every count == 1 and
#       stdout + rc equal the kill switch's.
#   H   QD-KINDS H7: a tracked C++ caller edited to call a [[deprecated]] function (archived-HEAD basis, second call): the
#       perf-shape row's rewrite test reads the delta side's body hashes from Facts, so body_hash == 1 (premise: the row is
#       there). Red before step 2: that test ran its own uncounted body-hash pass (body_hash=0), as the clone oracle did.
#   D   DETERMINISM: two clean-tree calls are byte-identical on stdout + rc.
#   T   QD-TYPE3-RECORD (clones.h): once the fixture's signatures are settled, a clean-tree call is served BOTH clone values
#       from the VERB-FS record (two `[verbfs] clones served=1` lines; one before the change), the served value holds the
#       near-clone pair, and stdout + rc equal RIPWIRE_NO_VERBFS=1 (no record read or written).
#   T3  a near-clone member edited after the record was written: stdout + rc equal RIPWIRE_NO_VERBFS=1.
#   P   A SERVED FLOOR SAYS SO (non-NDEBUG fault switch RIPWIRE_FAULT_TYPE3_PAIR_CAP_ZERO: the near-miss pair cap is 0, so the
#       fixture reaches the cap a shipped corpus does not; its own cache directory, TMPDIR included: the ladder reads it first). The recording call discloses the cap; the
#       second call is served both clone values from the record AND discloses the cap again (red before the cap-hit digest:
#       the served value was a floor that said nothing); its stdout + rc equal the same fault under RIPWIRE_NO_VERBFS=1.
# Counts are deterministic; wall time is never asserted.
#
# Usage:  bash test/qdpassoncecheck.sh [BIN]   |   RIPWIRE_BIN=build/ripwire bash test/qdpassoncecheck.sh

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" qdpassoncecheck   # a binary that cannot run fails every arm: stop before them
command -v git >/dev/null 2>&1 || { echo "git required"; exit 2; }
echo "qdpassoncecheck: BIN=$BIN"

TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
REPO="$TMP/repo"; mkdir -p "$REPO/src" "$TMP/home" "$TMP/cache"
export HOME="$TMP/home" XDG_CACHE_HOME="$TMP/cache"

# Two near-copies (one statement differs, one renamed local) — a Type-3 pair, not an exact Type-1/2 group.
cat > "$REPO/src/near.c" <<'EOF'
int sum_positive( const int* values, int count, int limit )
{
    int total = 0;
    for( int i = 0; i < count; ++i )
    {
        if( values[i] > 0 && values[i] < limit )
        {
            total += values[i];
        }
        else if( values[i] == limit )
        {
            total += limit / 2;
        }
    }
    return total;
}

int sum_positive_scaled( const int* values, int count, int limit )
{
    int acc = 0;
    for( int i = 0; i < count; ++i )
    {
        if( values[i] > 0 && values[i] < limit )
        {
            acc += values[i] * 3;
        }
        else if( values[i] == limit )
        {
            acc += limit / 2;
        }
    }
    return acc;
}
EOF
cat > "$REPO/src/other.c" <<'EOF'
int other_helper( int x )
{
    return x + 1;
}
EOF
# arm H: a deprecated function and an existing caller of its replacement
cat > "$REPO/src/dep.cpp" <<'EOF'
[[deprecated]] int old_api( int x )
{
    return x * 2;
}

int new_api( int x )
{
    return x * 3;
}

int caller_fn( int y )
{
    return new_api( y );
}
EOF
git -C "$REPO" init -q && git -C "$REPO" add -A \
  && git -C "$REPO" -c user.name=t -c user.email=t@t commit -qm seed || { echo "git fixture failed"; exit 2; }

# run_qd TAG [ENV=VALUE] — one --quality-delta call; out/err/rc land in $TMP/TAG.{out,err,rc}
run_qd(){
    ( cd "$REPO" && env ${2:+"$2"} RIPWIRE_STATS=1 "$BIN" . --quality-delta --legend=compact > "$TMP/$1.out" 2> "$TMP/$1.err" ); echo $? > "$TMP/$1.rc"
}
answered(){ [ "$( cat "$TMP/$1.rc" )" = 0 ] && grep -q '<quality-delta' "$TMP/$1.out"; }
field(){ sed -n "s/.*ripwire: quality-pass-runs.* $2=\([0-9][0-9]*\).*/\1/p" "$TMP/$1.err" | tail -1; }
# counts TAG NAME "field=want ..." — every listed field must read exactly its wanted count
counts(){
    local pair f want got
    if ! answered "$1"; then no "$2: the call exited $( cat "$TMP/$1.rc" ) with $( wc -c < "$TMP/$1.out" | tr -d ' ' ) B of answer (want rc 0 and a <quality-delta> answer)"; return; fi
    if ! grep -q 'ripwire: quality-pass-runs ' "$TMP/$1.err"; then no "$2: no 'quality-pass-runs' stats line on stderr"; return; fi
    for pair in $3; do
        f="${pair%%=*}"; want="${pair##*=}"; got="$( field "$1" "$f" )"
        if [ "$got" = "$want" ]; then ok "$2: $f=$got"; else no "$2: $f=${got:-absent} (want $want)"; fi
    done
}
same(){   # TAG REF NAME — stdout + rc byte-identical, both answered
    if ! answered "$1" || ! answered "$2"; then no "$3: a compared call did not answer (rc $( cat "$TMP/$1.rc" ) / $( cat "$TMP/$2.rc" ))"
    elif cmp -s "$TMP/$1.out" "$TMP/$2.out" && cmp -s "$TMP/$1.rc" "$TMP/$2.rc"; then ok "$3: stdout + rc byte-identical to the reference"
    else no "$3: the answer differs from the reference"; diff "$TMP/$1.out" "$TMP/$2.out" | head -4 | sed 's/^/    /'; fi
}
ALL1="keys=1 code_loc=1 public_api=1 body_hash=1 defect_sites=1 coupling=1 macro_ids=1 dead_evidence=1"

# ── C1 / K / D: clean tree, identity basis ────────────────────────────────────────────────────
run_qd clean
if grep -q 'head_basis="identity"' "$TMP/clean.out"; then ok "C1: premise — head_basis=\"identity\" on the root"; else no "C1: premise — the clean tree did not take the identity basis"; fi
counts clean C1 "$ALL1"
run_qd cleanref RIPWIRE_QD_NO_PASS_MEMO=1
counts cleanref K "keys=2 code_loc=2 public_api=2 macro_ids=2 dead_evidence=2"
same clean cleanref K
run_qd clean2
same clean2 clean D

# ── T: the near-miss pairs ride the clone record (QD-TYPE3-RECORD) ──────────────────────────────────────
sleep 3   # a record keeps a file's signature only once it is settled (two seconds, src/verbfs.h)
run_qd t1
if answered t1; then ok "T: the recording call answered"; else no "T: the recording call exited $( cat "$TMP/t1.rc" )"; fi
run_qd t2
run_qd tref RIPWIRE_NO_VERBFS=1
served="$( grep -c '^\[verbfs\] clones served=1 ' "$TMP/t2.err" )"
pairs="$( sed -n 's/.*ripwire: quality-passes .*type3_pairs=\([0-9][0-9]*\).*/\1/p' "$TMP/t2.err" | tail -1 )"
if [ "${pairs:-0}" -ge 1 ]; then ok "T: premise — the fixture's near-clone pair is in the served value (type3_pairs=$pairs)"; else no "T: premise — type3_pairs=${pairs:-absent} (want >= 1)"; fi
if [ "$served" = 2 ]; then ok "T: the exact groups and the near-miss pairs were both served from the record"; else no "T: $served '[verbfs] clones served=1' line(s) (want 2: the exact pass and the near-miss pass)"; fi
same t2 tref T

# ── P: a near-miss value computed at the pair cap is a floor; served from the record, it says so again ─────────────────
capped(){ ( cd "$REPO" && env TMPDIR="$TMP/cachep" XDG_CACHE_HOME="$TMP/cachep" RIPWIRE_FAULT_TYPE3_PAIR_CAP_ZERO=1 ${2:+"$2"} RIPWIRE_STATS=1 "$BIN" . --quality-delta --legend=compact > "$TMP/$1.out" 2> "$TMP/$1.err" ); echo $? > "$TMP/$1.rc"; }
caplines(){ grep -c 'Type-3 pair cap hit' "$TMP/$1.err"; }
mkdir -p "$TMP/cachep"
capped p1
if [ "$( caplines p1 )" -ge 1 ]; then
    ok "P: premise — the fault switch fires the pair cap on the recording call ($( caplines p1 ) disclosure line)"
    capped p2
    capped pref RIPWIRE_NO_VERBFS=1
    served="$( grep -c '^\[verbfs\] clones served=1 ' "$TMP/p2.err" )"
    if [ "$served" = 2 ]; then ok "P: premise — both clone values were served from the record"; else no "P: $served '[verbfs] clones served=1' line(s) (want 2)"; fi
    if [ "$( caplines p2 )" -ge 1 ]; then ok "P: the served capped value discloses the cap"; else no "P: the served value is a floor and its call said nothing"; fi
    same p2 pref P
else
    printf '  INFO  P this binary compiles fault switches out (NDEBUG); the arm runs on the plain-flavour leg\n'
fi

# ── U: an untracked file — identity basis with a baseline-file mask ───────────────────────────────────
printf 'int untracked_helper( int z )\n{\n    return z - 1;\n}\n' > "$REPO/src/untracked.c"
run_qd untr
run_qd untrref RIPWIRE_QD_NO_PASS_MEMO=1
if grep -q 'head_basis="identity"' "$TMP/untr.out"; then ok "U: premise — head_basis=\"identity\" with an untracked file"; else no "U: premise — the untracked-file tree did not take the identity basis"; fi
counts untr U "keys=1 code_loc=1 public_api=1 body_hash=1 defect_sites=2 coupling=1 macro_ids=1 dead_evidence=1"
same untr untrref U
rm -f "$REPO/src/untracked.c"

# ── M: one edited tracked file, archived-HEAD basis; the second call reads the HEAD side from the cache ────
printf 'int other_helper2( int y )\n{\n    if( y > 3 )\n    {\n        return y * 2;\n    }\n    return y;\n}\n' >> "$REPO/src/other.c"
run_qd mod1
if answered mod1; then ok "M: the first modified-tree call answered"; else no "M: the first modified-tree call exited $( cat "$TMP/mod1.rc" )"; fi
run_qd mod2
run_qd modref RIPWIRE_QD_NO_PASS_MEMO=1
if answered mod2 && ! grep -q 'head_basis=' "$TMP/mod2.out"; then ok "M: premise — archived-HEAD basis (no head_basis=)"; else no "M: premise — the modified tree did not take the archived basis"; fi
counts mod2 M "keys=1 code_loc=1 public_api=1 defect_sites=1 coupling=1 macro_ids=1 dead_evidence=1"   # body_hash: read only when a kind asks (arm H)
same mod2 modref M

# ── H: the delta side's body hashes, read by perf-shape's rewrite test, come from Facts (QD-KINDS H7) ─────────────────
python3 - "$REPO/src/dep.cpp" <<'PY' || { echo "fixture edit failed"; exit 2; }
import sys
p = sys.argv[1]; t = open( p ).read()
assert t.count( "return new_api( y );" ) == 1
open( p, "w" ).write( t.replace( "return new_api( y );", "return new_api( y ) + old_api( y );" ) )
PY
run_qd hp1
if answered hp1; then ok "H: the first edited-tree call answered"; else no "H: the first edited-tree call exited $( cat "$TMP/hp1.rc" )"; fi
run_qd hp2
run_qd hpref RIPWIRE_QD_NO_PASS_MEMO=1
if answered hp2 && grep -q '<r kind="perf-shape"[^>]*caller_fn' "$TMP/hp2.out"; then ok "H: premise — the perf-shape row on the edited caller (its rewrite test ran)"; else no "H: premise — no perf-shape row on caller_fn"; fi
counts hp2 H "body_hash=1 dead_evidence=1"
same hp2 hpref H
git -C "$REPO" checkout -q -- src/dep.cpp

# ── T3: a near-clone member edited after the record was written: the answer is the unrecorded one ───────────
python3 - "$REPO/src/near.c" <<'PY' || { echo "fixture edit failed"; exit 2; }
import sys
p = sys.argv[1]; t = open( p ).read()
assert t.count( "acc += limit / 2;" ) == 1
open( p, "w" ).write( t.replace( "acc += limit / 2;", "acc += limit / 3 + count;\n            acc -= 1;" ) )
PY
run_qd edit
run_qd editref RIPWIRE_NO_VERBFS=1
same edit editref T3

if [ "$fail" -ne 0 ]; then echo "qdpassoncecheck: FAIL"; exit 1; fi
echo "qdpassoncecheck: OK"
exit 0
