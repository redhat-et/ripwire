#!/usr/bin/env bash
# channelhopcheck.sh — CHANNEL-HOP (#547; src/channelsites.h ChannelOwners, src/backhops.h QueueHops, src/pathgaps.h
# BridgeVia::Channel): a Go send on a struct's channel field hands off to the function that receives from that field, and both
# hedged walks follow the hand-off.
#
# THE DEFECT. A worker pool (`Submit` sends on `p.jobs`, `worker` ranges over it and calls `process`) has no call edge from the
# sender to the receiver: --path=Submit,process found no path and no bridge, and --impact=process never named Submit.
#
# THE CONTRACT. A send `x.F <- v` pairs with a receive `<-x.F` / `for … range x.F` when both operands are identifiers whose
# innermost written type (parameter, receiver, `var`, `x := T{}` / `&T{}`) is the SAME struct of the same package, and the field
# is the same. The reader is the receiving function. Every such hop is HEDGED: reaches= / reachable= / hops= / proven= never
# move. The --impact ring lists it as a d=1 row (`<rh … via="channel" … d="1" cands=K/>`), counts it, and composes it within 16
# senders; the --path bridge crosses it (`<s … via="channel" cands=K/>`).
#
# ARMS (fixture test/channelhopfix; W, N5 and N6 write their own trees)
#   (Q1) --impact=worker lists Submit via="channel" d="1" cands="1"; reaches= does not move.
#   (Q2) --impact=process counts Submit under reaches_hedged= only, through worker, its direct proven caller; --impact=audit, one
#        call further down, stays as it was: the ring takes the hop into a direct caller alone.
#   (Q3) --path=Submit,process and --path=publish,Collect cross once via="channel"; reachable="0", proven="0".
#   (Q4) a select's send and receive cases, a parenthesised operand, a parameter / local of the type, a goroutine's body, a
#        generic struct.
#   (N1) two structs with a field of one name; (N2) the same struct and field name in another package.
#   (N3) a field only closed, only sent on, or a map of channels; a range over a slice field; local and parameter channels.
#   (N4) an inner variable of another type shadows the outer one.
#   (N5) a type of the same name declared inside the function; (N6) a type only a _test.go file declares.
#   (W1) 16 senders compose their 16 proven callers (32); 17 are counted (17) and compose nothing.
#   (O1) a sender to of= itself is listed before a sender to a direct caller of of=, however many functions send to of=.
#   (T1) a function that receives and sends on one field is no way in to itself.
#   (J1) the JSON twin; (M1) MCP impact and path_between equal the CLI; (L1) the channel clause rides only with a channel row.
#   (G1) known gaps, no hop today: an embedded struct's field, a variable typed by a call's result, a struct reached through a
#        field, a struct of another package.
#   Mutant: let ChannelOwners::structOf answer one id for every struct, and N1, N2, N4 and N5 fail.
#
# Usage: test/channelhopcheck.sh [BIN]   (BIN defaults to RIPWIRE_BIN, then build/ripwire)
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
echo "channelhopcheck: BIN=$BIN"
[ -x "$BIN" ] || { echo "  FAIL  no ripwire binary at $BIN — build first"; exit 2; }
command -v python3 >/dev/null 2>&1 || { echo "  FAIL  python3 required"; exit 2; }
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
cp -R "$ROOT/test/channelhopfix" "$TMP/fix" || { echo "  FAIL  no fixture"; exit 2; }

mkdir -p "$TMP/w16" "$TMP/w17" "$TMP/local" "$TMP/tests"
for n in 16 17; do
    {
        printf 'package hub\n\ntype Hub struct{ q chan int }\n\nfunc (h *Hub) drain() int { return <-h.q }\n'
        for i in $( seq 1 "$n" ); do printf '\nfunc (h *Hub) p%s() { h.q <- %s }\n\nfunc c%s(h *Hub) { h.p%s() }\n' "$i" "$i" "$i" "$i"; done
    } > "$TMP/w$n/hub.go"
done
# (N5) inside sendLocal, Job is the function's own type; sendOuter's Job is the package's
cat > "$TMP/local/local.go" <<'EOF'
package local

type Job struct{ done chan int }

func (j *Job) wait() int { return <-j.done }

func sendOuter(j *Job) { j.done <- 1 }

func sendNamed() {
	type Job other
	var j Job
	j.done <- 1
}

type other struct{ done chan int }

func sendLocal() {
	type Job struct{ done chan int }
	j := &Job{done: make(chan int, 1)}
	j.done <- 1
}
EOF
# (N6) `package tests` and `package tests_test` share a directory and a type name: rig.go's Real is not the test file's
cat > "$TMP/tests/rig.go" <<'EOF'
package tests

type Real struct{ c chan int }

func (r *Real) recv() int { return <-r.c }

func (r *Real) push() { r.c <- 1 }
EOF
cat > "$TMP/tests/rig_test.go" <<'EOF'
package tests_test

type Real struct{ c chan int }

func (r *Real) recvInTest() int { return <-r.c }

func (r *Real) pushInTest() { r.c <- 1 }
EOF

python3 - "$BIN" "$TMP" <<'PY'
import json, re, shutil, subprocess, sys
binp, tmp = sys.argv[1], sys.argv[2]
fail = 0
def ok( m ): print( "  PASS  " + m )
def no( m ):
    global fail
    fail = 1
    print( "  FAIL  " + m )
def run( d, *args ):
    """One answer, read only off a run that succeeded and printed a root."""
    p = subprocess.run( [ binp, d, "--no-cache", *args ], cwd = d, capture_output = True, text = True, timeout = 120 )
    if p.returncode != 0 or not re.search( r'<(path|impact) |^\{"', p.stdout ):
        return None
    return p.stdout
def body( t ):
    return re.sub( r'<!--.*?-->', '', t or "", flags = re.S )
def root( t, tag ):
    m = re.search( r'<' + tag + r' [^>]*>', body( t ) )
    return m.group( 0 ) if m else ""
def bridge( t ):
    m = re.search( r'<bridge .*?</bridge>', body( t ) )
    return m.group( 0 ) if m else ""
def ring( t ):
    m = re.search( r'<ring .*?</ring>', body( t ) )
    return m.group( 0 ) if m else ""
def attr( el, name ):
    m = re.search( r'\s' + name + r'="([^"]*)"', el or "" )
    return m.group( 1 ) if m else None
def last( name ):
    return ( name or "" ).split( "." )[ -1 ]
def check( label, cond, detail = "" ):
    ( ok if cond else no )( label + ( "" if cond else " — " + detail ) )
def crow( t, by ):
    """The channel d=1 row whose called_by ends in `by`, or ""."""
    return next( ( r for r in re.findall( r'<rh [^>]*/>', ring( t ) ) if attr( r, "via" ) == "channel" and last( attr( r, "called_by" ) ) == by ), "" )
def senders( t ):
    return sorted( last( attr( r, "called_by" ) ) for r in re.findall( r'<rh [^>]*/>', ring( t ) ) if attr( r, "via" ) == "channel" )
def silent( d, sym ):
    """--impact=sym answered, and with no channel hop and no hedged count at all."""
    t = run( d, "--impact=" + sym )
    r = root( t, "impact" )
    return r != "" and 'via="channel"' not in body( t ) and attr( r, "reaches_hedged" ) is None, ( ring( t ) or r )[:400]
F = tmp + "/fix"

# ── Q: the hand-off ─────────────────────────────────────────────────────────────────────────────────────────────────
t1 = run( F, "--impact=worker" ); r1 = root( t1, "impact" ); q1 = crow( t1, "Submit" )
check( "(Q1) --impact=worker lists Submit as a channel hop: d=\"1\" cands=\"1\", called_at= the send",
       attr( q1, "d" ) == "1" and attr( q1, "cands" ) == "1" and ( attr( q1, "called_at" ) or "" ).endswith( "pool.go:18" ) and last( attr( q1, "calls" ) ) == "worker", ( ring( t1 ) or r1 )[:500] )
check( "(Q1) reaches= is the proven count alone (New, Run)", attr( r1, "reaches" ) == "2", r1[:300] )
t2 = run( F, "--impact=process" ); r2 = root( t2, "impact" )
check( "(Q2) --impact=process: reaches= stays 3 (worker, New, Run), Submit is counted in reaches_hedged=1",
       attr( r2, "reaches" ) == "3" and attr( r2, "reaches_hedged" ) == "1" and last( attr( crow( t2, "Submit" ), "calls" ) ) == "worker", ( r2 + ring( t2 ) )[:500] )
good, detail = silent( F, "audit" )
check( "(Q2) --impact=audit, two proven calls behind the receive: no channel hop", good and attr( root( run( F, "--impact=audit" ), "impact" ), "reaches" ) == "4", detail )
t3 = run( F, "--path=Submit,process" ); b3 = bridge( t3 ); r3 = root( t3, "path" )
check( "(Q3) --path=Submit,process: a hedged bridge Submit -> worker via=\"channel\" -> process; reachable=0 hops=0",
       attr( r3, "reachable" ) == "0" and attr( r3, "hops" ) == "0" and attr( b3, "proven" ) == "0" and attr( b3, "crossings" ) == "1"
       and re.search( r'<s [^>]*n="[^"]*worker"[^>]*via="channel" cands="1"', b3 ) is not None and re.search( r'n="[^"]*process"', b3 ) is not None, ( b3 or r3 )[:500] )
t4 = run( F, "--path=publish,Collect" ); b4 = bridge( t4 )
check( "(Q3) --path=publish,Collect: the second field of the same struct, a plain receive",
       attr( root( t4, "path" ), "reachable" ) == "0" and re.search( r'n="[^"]*Collect"[^>]*via="channel"', b4 ) is not None, ( b4 or root( t4, "path" ) )[:500] )
for sym, want, why in ( ( "SelectReceive", [ "Feed", "Halt", "Pipe", "SelectSend" ], "select cases, a parenthesised operand, a parameter, a local built in place" ),
                        ( "Spawn", [ "Feed", "Pipe", "SelectSend" ], "a goroutine's body belongs to the function that starts it" ),
                        ( "Take", [ "Put" ], "a generic struct" ) ):
    t = run( F, "--impact=" + sym )
    check( "(Q4) the senders of %s are %s: %s" % ( sym, ", ".join( want ), why ), senders( t ) == want, repr( senders( t ) ) )

# ── N: what is not a hand-off ───────────────────────────────────────────────────────────────────────────────────────
for arm, sym, why in ( ( "N1", "DrainRight", "a send on Left.jobs is none on Right.jobs" ), ( "N1", "leftOver", "and it reaches nothing behind that reader" ),
                       ( "N2", "StoreOnly", "package pool's Pool.jobs is another struct" ),
                       ( "N3", "CloseOnly", "close() is no send" ), ( "N3", "SendOnly", "a field nobody receives from" ), ( "N3", "MapReceive", "a map of channels" ),
                       ( "N3", "SliceRange", "a range over a slice" ), ( "T1", "Echo", "a function that receives and re-sends is no way in to itself" ) ):
    good, detail = silent( F, sym )
    check( "(%s) --impact=%s has no channel hop: %s" % ( arm, sym, why ), good, detail )
t5 = run( F, "--impact=paramReceive" )
check( "(N3) a channel handed over as an argument: LocalSend stays a proven caller, no channel hop",
       attr( root( t5, "impact" ), "reaches" ) == "1" and 'via="channel"' not in body( t5 ), root( t5, "impact" )[:300] )
check( "(N4) Shadow sends on the inner h, an Other", "Shadow" not in senders( run( F, "--impact=SelectReceive" ) ), "" )
t6 = run( tmp + "/local", "--impact=wait" )
check( "(N5) a type declared inside the function, a struct or not, is not the package's: sendOuter alone", senders( t6 ) == [ "sendOuter" ], repr( senders( t6 ) ) )
check( "(N6) rig.go's Real is its own, not the test file's", senders( run( tmp + "/tests", "--impact=recv" ) ) == [ "push" ], repr( senders( run( tmp + "/tests", "--impact=recv" ) ) ) )
check( "(N6) ... and the test file's Real is the test file's", senders( run( tmp + "/tests", "--impact=recvInTest" ) ) == [ "pushInTest" ], repr( senders( run( tmp + "/tests", "--impact=recvInTest" ) ) ) )

# ── W: width ────────────────────────────────────────────────────────────────────────────────────────────────────────
r7 = root( run( tmp + "/w16", "--impact=drain" ), "impact" )
check( "(W1) 16 senders compose: reaches_hedged=32 (16 senders and their 16 proven callers)", attr( r7, "reaches_hedged" ) == "32", r7[:300] )
t8 = run( tmp + "/w17", "--impact=drain" ); r8 = root( t8, "impact" )
check( "(W1) 17 senders are counted, their proven callers are not: reaches_hedged=17, 16 rows shown of 17",
       attr( r8, "reaches_hedged" ) == "17" and attr( ring( t8 ), "total" ) == "17" and attr( ring( t8 ), "shown" ) == "16", ( r8 + ring( t8 ) )[:400] )
p17 = run( tmp + "/w17", "--path=c1,drain" )
check( "(W1) a path composes through one of 16 senders and through none of 17",
       'via="channel"' in bridge( run( tmp + "/w16", "--path=c1,drain" ) ) and root( p17, "path" ) != "" and 'via="channel"' not in bridge( p17 ),
       ( root( p17, "path" ) or "no answer" )[:200] + bridge( p17 )[:300] )

to = [ last( attr( r, "called_by" ) ) for r in re.findall( r'<rh [^>]*/>', ring( run( F, "--impact=take" ) ) ) ]
check( "(O1) --impact=take lists its own two senders before serve's single one", to == [ "put", "putAll", "halt" ], repr( to ) )

# ── G: known gaps, pinned so that closing one is a visible change ───────────────────────────────────────────────────
good, detail = silent( F, "Drain" )
check( "(G1) known gap: a send through an embedding struct, a call's result or another field is no hop into Drain", good, detail )
good, detail = silent( F, "DrainShared" )
check( "(G1) known gap: a send on another package's struct is no hop into DrainShared", good, detail )

# ── J / M / L: twins and legends ────────────────────────────────────────────────────────────────────────────────────
tj = run( F, "--impact=worker", "--json" ) or "{}"
try:
    j = json.loads( tj )
except ValueError:
    j = {}
jrows = [ r for r in j.get( "ring", {} ).get( "rows", [] ) if r.get( "via" ) == "channel" and last( r.get( "called_by", "" ) ) == "Submit" ]
check( "(J1) the JSON twin spells via/d/cands with the XML names (d:1, cands:1)", len( jrows ) == 1 and jrows[ 0 ].get( "d" ) == 1 and jrows[ 0 ].get( "cands" ) == 1, repr( tj[:400] ) )
reqs = [ { "jsonrpc": "2.0", "id": 0, "method": "initialize", "params": { "protocolVersion": "2024-11-05", "capabilities": {}, "clientInfo": { "name": "g", "version": "1" } } },
         { "jsonrpc": "2.0", "id": 1, "method": "tools/call", "params": { "name": "impact", "arguments": { "path": F, "symbol": "worker" } } },
         { "jsonrpc": "2.0", "id": 2, "method": "tools/call", "params": { "name": "path_between", "arguments": { "path": F, "from": "Submit", "to": "process" } } } ]
p = subprocess.run( [ binp, "--mcp", "--mcp-legend=inline" ], input = "".join( json.dumps( x ) + "\n" for x in reqs ), capture_output = True, text = True, timeout = 120 )
resp = {}
for line in p.stdout.splitlines():
    try:
        o = json.loads( line )
    except ValueError:
        continue
    if isinstance( o.get( "id" ), int ) and o[ "id" ] > 0:
        resp[ o[ "id" ] ] = "".join( c.get( "text", "" ) for c in o.get( "result", {} ).get( "content", [] ) )
check( "(M1) MCP impact: the same <ring> with the channel row as the CLI", 'via="channel"' in ring( t1 ) and ring( resp.get( 1, "" ) ) == ring( t1 ), repr( resp.get( 1, "" )[-300:] ) )
check( "(M1) MCP path_between: the same channel <bridge> as the CLI", 'via="channel"' in b3 and bridge( resp.get( 2, "" ) ) == b3, repr( resp.get( 2, "" )[-300:] ) )
imf = run( F, "--impact=worker", "--legend=full" ) or ""; pf = run( F, "--path=Submit,process", "--legend=full" ) or ""; none = run( F, "--impact=StoreOnly", "--legend=full" ) or ""
check( "(L1) the channel clause rides on a channel ring and a channel bridge, and names the d=1 ring", all( "rh via=channel" in x for x in ( imf, pf ) ) and "<ring d=1" in imf, imf[:200] )
check( "(L1) the clause is present-only: an answer without a channel row lacks it", none != "" and "via=channel" not in none, "" )
check( "(L1) no queue clause rides with a channel row", imf != "" and "rh via=queue" not in imf, "" )
if shutil.which( "xmllint" ):
    for label, doc in ( ( "impact", imf ), ( "path", pf ) ):
        x = subprocess.run( [ "xmllint", "--noout", "-" ], input = doc, capture_output = True, text = True )
        check( "(L1) the %s answer with the channel clause parses as XML" % label, x.returncode == 0 and doc != "", x.stderr[:300] )
else:
    print( "  SKIP  (L1) xmllint not installed: the well-formedness arm needs it" )
sys.exit( fail )
PY
rc=$?   # the harness's own status, read immediately: 0 every arm passed, 1 an arm failed, anything else a crash
fail=0
if [ "$rc" -ne 0 ]; then
    printf '  FAIL  the arm harness exited %s (an arm failed above, or the harness crashed)\n' "$rc"
    fail=1
fi
[ "$fail" = 0 ] && echo "ALL PASS" || echo "FAILURES ABOVE"
exit "$fail"
