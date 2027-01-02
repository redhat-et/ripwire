#!/usr/bin/env bash
# situgivencheck.sh — `--situ --task=GOAL` and `--edit-check=SYM --task=GOAL` (and the MCP `situational_awareness` /
# `edit_check` verbs' `task` field): after an edit, the functions likely to change too (src/forgiven.h likelyPartners).
#
# WHAT IT IS FOR. Mid-task, the agent has edited one or more functions of a fix and asks "what else changes with them?". --given
# answers that on --for (the edited function as a confirmed site, the task's own ranking around it). This puts the same ranking where
# the agent already is after an edit: --situ (anchors = the functions the git diff touched) and --edit-check (anchor = SYM). Several
# anchors are merged as the anchor study chose (sprint073/fn073/ideation/COEDIT_LOOKUP.md, "situ anchor options"): each anchor's own
# --given head, merged by best rank. Without --task nothing changes: the co-edit gain is the task text's (symbol-only --given is no
# better than plain --for), so a task-less answer gets no section, byte for byte.
#
# WHAT THIS GATE ASSERTS, on a two-file Python fixture with one committed baseline and one edited function:
#   (R) refusals: --task alone (no verb) still refuses and names --situ/--edit-check as verbs that take it; --task with
#       --edit-check --dry-run refuses (the preview answers about a spliced tree, the partners about the disk);
#   (S) --situ: without --task there is no [4] section; with --task the [4] "likely to change too" section lists the caller in the
#       same class (`add_order`) with via= the edited function and why= naming the call, never lists the edited function itself, and
#       the report with its [4] block removed is byte-identical to the task-less report (the section is purely additive);
#       --situ=FILES (never narrowed: no function-level anchor) says so instead of guessing;
#   (E) --edit-check: without --task no <lk> row and no likely= attribute; with --task <lk> rows list `add_order`, never SYM itself,
#       every new attribute (likely= n= p= why=) is defined in the answer's own legend, and the document stays well-formed;
#   (D) deterministic: the same call twice is byte-identical (both verbs);
#   (M) MCP: situational_awareness{task} carries a "likely" array naming add_order, and none without task; edit_check{task} carries
#       the same <lk> rows as the CLI; task:"" refuses (-32602) rather than reading as absent.
#
# Usage:  bash test/situgivencheck.sh [BIN]   |   RIPWIRE_BIN=build/ripwire bash test/situgivencheck.sh
# Exits non-zero on any failure.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" situgivencheck   # a binary that cannot run fails every arm: stop before them
command -v python3 >/dev/null 2>&1 || { echo "python3 required"; exit 2; }
command -v git >/dev/null 2>&1 || { echo "git required"; exit 2; }
echo "situgivencheck: BIN=$BIN"

# ── the fixture: an order book whose quantity check is the edit, one unrelated billing module ──────────────────────────────────────
FX="$TMP/fx"
mkdir -p "$FX/pkg" "$FX/tests"
cat > "$FX/pkg/orders.py" <<'EOF'
class OrderBook:
    def __init__(self):
        self.orders = []

    def add_order(self, item, quantity):
        order = self.validate_quantity(item, quantity)
        self.orders.append(order)
        return order

    def validate_quantity(self, item, quantity):
        if quantity < 0:
            raise ValueError("negative quantity")
        return (item, quantity)

    def total_quantity(self):
        return sum(q for _, q in self.orders)


def format_receipt(order):
    item, quantity = order
    return "%s x%d" % (item, quantity)
EOF
cat > "$FX/pkg/billing.py" <<'EOF'
def charge_card(amount, currency):
    return (amount, currency)


def refund_card(amount, currency):
    return (-amount, currency)
EOF
cat > "$FX/tests/test_orders.py" <<'EOF'
from pkg.orders import OrderBook


def test_add_order():
    return OrderBook().add_order("pen", 2)
EOF
( cd "$FX" && git init -q -b main >/dev/null 2>&1
  git config user.email rw@example.invalid; git config user.name ripwire
  git add -A >/dev/null 2>&1
  GIT_AUTHOR_DATE='2026-01-01T00:00:00 +0000' GIT_COMMITTER_DATE='2026-01-01T00:00:00 +0000' \
    git commit -q -m seed >/dev/null 2>&1 ) || { echo "git fixture setup failed"; exit 2; }
# the edit: the quantity check now rejects zero (a body-only hunk inside validate_quantity — a narrowed, function-level change set)
python3 - "$FX/pkg/orders.py" <<'PY'
import sys
p = sys.argv[1]; s = open( p ).read(); open( p, "w" ).write( s.replace( "if quantity < 0:", "if quantity <= 0:" ) )
PY
TASK="Adding an order with zero quantity should be rejected: validate_quantity accepts quantity 0, so add_order stores an empty order in the order book"
SYM="validate_quantity"

# ── (R) refusals ───────────────────────────────────────────────────────────────────────────────────────────────────────────────────
"$BIN" "$FX" --task="$TASK" --no-cache >/dev/null 2>"$TMP/r1.err"; rc=$?
if [ $rc -ne 0 ] && grep -q -- "--situ" "$TMP/r1.err" && grep -q -- "--edit-check" "$TMP/r1.err"; then ok "(R1) --task alone refuses and names --situ / --edit-check"
else no "(R1) --task alone: rc=$rc, stderr '$( head -c 200 "$TMP/r1.err" )'"; fi
printf 'def validate_quantity(self, item, quantity):\n    return (item, quantity)\n' > "$TMP/payload.py"
"$BIN" "$FX" --edit-check="$SYM" --dry-run --edit-payload="$TMP/payload.py" --task="$TASK" --no-cache >/dev/null 2>"$TMP/r2.err"; rc=$?
if [ $rc -ne 0 ] && grep -q -- "--task" "$TMP/r2.err" && grep -q -- "--dry-run" "$TMP/r2.err"; then ok "(R2) --task with --edit-check --dry-run refuses"
else no "(R2) --edit-check --dry-run --task: rc=$rc, stderr '$( head -c 200 "$TMP/r2.err" )'"; fi

# ── (S) --situ ─────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
"$BIN" "$FX" --situ --no-cache > "$TMP/s0.txt" 2>/dev/null
"$BIN" "$FX" --situ --task="$TASK" --no-cache > "$TMP/s1.txt" 2>/dev/null
"$BIN" "$FX" --situ --task="$TASK" --no-cache > "$TMP/s1b.txt" 2>/dev/null
if [ -s "$TMP/s0.txt" ] && ! grep -q "likely to change too" "$TMP/s0.txt"; then ok "(S0) --situ without --task: no [4] section"
else no "(S0) --situ without --task carries a likely-to-change section (or is empty)"; fi
# the [4] block: its header line and every following line indented deeper than the section headers, up to the next section/next: line
python3 - "$TMP/s1.txt" "$TMP/s1.block" "$TMP/s1.rest" <<'PY'
import sys
lines = open( sys.argv[1], encoding="utf-8" ).read().split( "\n" ); block = []; rest = []; inb = False
for ln in lines:
    if ln.startswith( "  [4] likely to change too" ): inb = True; block.append( ln ); continue
    if inb and ln.startswith( "        " ): block.append( ln ); continue
    inb = False; rest.append( ln )
open( sys.argv[2], "w", encoding="utf-8" ).write( "\n".join( block ) )
open( sys.argv[3], "w", encoding="utf-8" ).write( "\n".join( rest ) )
PY
if grep -q "^  \[4\] likely to change too" "$TMP/s1.block"; then ok "(S1) --situ --task: the [4] likely-to-change-too section is present"
else no "(S1) --situ --task: no [4] section: $( grep -m3 '^  \[' "$TMP/s1.txt" | tr '\n' ' ' )"; fi
if grep -q "add_order.*via=validate_quantity.*why=[a-z,0-9]*call" "$TMP/s1.block"; then ok "(S2) the caller add_order is listed via=validate_quantity, why= naming the call"
else no "(S2) no add_order row via=validate_quantity with why=…call: $( tr '\n' '|' < "$TMP/s1.block" | head -c 400 )"; fi
if [ -s "$TMP/s1.block" ] && ! grep -q "orders.py:OrderBook.validate_quantity " "$TMP/s1.block"; then ok "(S3) the edited function itself is not a row"
else no "(S3) the edited function is listed as likely to change too (or there is no [4] block to read)"; fi
if cmp -s "$TMP/s1.rest" "$TMP/s0.txt"; then ok "(S4) the report minus its [4] block is byte-identical to the task-less report"
else no "(S4) --task moved bytes outside [4]: $( diff "$TMP/s0.txt" "$TMP/s1.rest" | grep -m2 '^[<>]' | tr '\n' ' ' | head -c 300 )"; fi
"$BIN" "$FX" --situ=pkg/orders.py --task="$TASK" --no-cache > "$TMP/s5.txt" 2>/dev/null
if grep -q "^  \[4\] likely to change too.*no function-level" "$TMP/s5.txt"; then ok "(S5) --situ=FILES (never narrowed) says there is no function-level anchor"
else no "(S5) --situ=FILES --task: $( grep -m1 '\[4\]' "$TMP/s5.txt" | head -c 200 )"; fi

# ── (E) --edit-check ───────────────────────────────────────────────────────────────────────────────────────────────────────────────
"$BIN" "$FX" --edit-check="$SYM" --no-cache > "$TMP/e0.xml" 2>/dev/null
"$BIN" "$FX" --edit-check="$SYM" --task="$TASK" --no-cache > "$TMP/e1.xml" 2>/dev/null
"$BIN" "$FX" --edit-check="$SYM" --task="$TASK" --no-cache > "$TMP/e1b.xml" 2>/dev/null
if [ -s "$TMP/e0.xml" ] && ! grep -q "<lk " "$TMP/e0.xml" && ! grep -q ' likely="' "$TMP/e0.xml"; then ok "(E0) --edit-check without --task: no <lk> row, no likely="
else no "(E0) --edit-check without --task carries likely partners (or is empty)"; fi
python3 - "$TMP/e1.xml" > "$TMP/e1.chk" <<'PY'
import sys, re, xml.etree.ElementTree as ET
doc = open( sys.argv[1], encoding="utf-8" ).read()
try: root = ET.fromstring( doc )   # the whole document, legend comment included: what a consumer parses
except Exception as e: print( "XMLERR", e ); sys.exit( 0 )
legend = doc[ : doc.index( "-->" ) ] if doc.startswith( "<!--" ) else ""
rows = root.findall( "lk" )
print( "ROWS", len( rows ), root.get( "likely", "" ) )
for r in rows: print( "ROW", r.get( "n", "" ), r.get( "p", "" ), r.get( "why", "" ) )
for a in ( "likely=", "<lk", "why=" ): print( "DEF", a, int( a in legend ) )
PY
if grep -q "^ROWS [1-9]" "$TMP/e1.chk" && [ "$( awk '/^ROWS/{print ($2==$3)}' "$TMP/e1.chk" )" = "1" ]; then ok "(E1) --edit-check --task: <lk> rows present, likely= counts them"
else no "(E1) --edit-check --task: $( head -3 "$TMP/e1.chk" | tr '\n' ' ' )"; fi
if grep -q "^ROW OrderBook.add_order .*call" "$TMP/e1.chk"; then ok "(E2) add_order is an <lk> row, why= naming the call"
else no "(E2) no add_order <lk> row with why=…call: $( grep '^ROW' "$TMP/e1.chk" | tr '\n' '|' | head -c 300 )"; fi
if grep -q "^ROW " "$TMP/e1.chk" && ! grep -q "^ROW OrderBook.validate_quantity " "$TMP/e1.chk"; then ok "(E3) SYM itself is not an <lk> row"
else no "(E3) SYM is listed as its own partner (or there are no <lk> rows to read)"; fi
if [ "$( grep -c '^DEF .* 1$' "$TMP/e1.chk" )" = "3" ]; then ok "(E4) likely= / <lk> / why= are defined in the answer's own legend"
else no "(E4) legend misses: $( grep '^DEF .* 0$' "$TMP/e1.chk" | tr '\n' ' ' )"; fi
if ! grep -q "^XMLERR" "$TMP/e1.chk"; then ok "(E5) the --task answer parses as XML"
else no "(E5) $( cat "$TMP/e1.chk" | head -c 200 )"; fi

# ── (D) determinism ────────────────────────────────────────────────────────────────────────────────────────────────────────────────
if [ -s "$TMP/s1.block" ] && grep -q "<lk " "$TMP/e1.xml" && cmp -s "$TMP/s1.txt" "$TMP/s1b.txt" && cmp -s "$TMP/e1.xml" "$TMP/e1b.xml"; then ok "(D) --situ --task and --edit-check --task are byte-identical run to run"
else no "(D) a --task answer differs between two identical runs (or carries no partners to compare)"; fi

# ── (M) MCP ────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
cat > "$TMP/mcp.py" <<'PY'
import json, subprocess, sys
binp, corpus, task, sym, out = sys.argv[ 1:6 ]
reqs = [ ( "situational_awareness", { "path": corpus, "task": task } ),
         ( "situational_awareness", { "path": corpus } ),
         ( "edit_check", { "path": corpus, "symbol": sym, "task": task } ),
         ( "edit_check", { "path": corpus, "symbol": sym } ),
         ( "situational_awareness", { "path": corpus, "task": "" } ),
         ( "edit_check", { "path": corpus, "symbol": sym, "task": "" } ) ]
lines = [ json.dumps( { "jsonrpc": "2.0", "id": n, "method": "tools/call", "params": { "name": v, "arguments": a } } ) for n, ( v, a ) in enumerate( reqs, 1 ) ]
p = subprocess.run( [ binp, "--mcp" ], input = "\n".join( lines ) + "\n", capture_output = True, text = True )
byId = {}
for ln in p.stdout.splitlines():
    try: d = json.loads( ln )
    except Exception: continue
    if d.get( "id" ) is not None: byId[ d[ "id" ] ] = d
def text( n ):
    c = byId.get( n, {} ).get( "result", {} ).get( "content" ) or [ {} ]
    return c[ 0 ].get( "text", "" )
for n in range( 1, 5 ): open( f"{out}.{n}", "w", encoding = "utf-8" ).write( text( n ) )
for n in ( 5, 6 ): open( f"{out}.{n}", "w" ).write( str( byId.get( n, {} ).get( "error", {} ).get( "code", "" ) ) )
PY
python3 "$TMP/mcp.py" "$BIN" "$FX" "$TASK" "$SYM" "$TMP/m"
python3 - "$TMP/m.1" "$TMP/m.2" > "$TMP/m.chk" <<'PY'
import json, sys
def load( p ):
    try: return json.loads( open( p, encoding="utf-8" ).read() )
    except Exception: return None
a, b = load( sys.argv[1] ), load( sys.argv[2] )
print( "A", "likely" in ( a or {} ), any( "add_order" in json.dumps( r ) for r in ( a or {} ).get( "likely", [] ) ) )
print( "B", b is not None and "likely" not in b )
PY
if grep -q "^A True True" "$TMP/m.chk" && grep -q "^B True" "$TMP/m.chk"; then ok "(M1) MCP situational_awareness: \"likely\" names add_order with task, absent without"
else no "(M1) MCP situational_awareness: $( tr '\n' ' ' < "$TMP/m.chk" ) $( head -c 200 "$TMP/m.1" )"; fi
grep -o '<lk [^>]*>' "$TMP/e1.xml" > "$TMP/c.lk"; grep -o '<lk [^>]*>' "$TMP/m.3" > "$TMP/m.lk"
if [ -s "$TMP/c.lk" ] && cmp -s "$TMP/c.lk" "$TMP/m.lk" && ! grep -q "<lk " "$TMP/m.4"; then ok "(M2) MCP edit_check{task}: the same <lk> rows as the CLI; none without task"
else no "(M2) MCP edit_check <lk> rows differ from the CLI: $( diff "$TMP/c.lk" "$TMP/m.lk" | grep -m2 '^[<>]' | tr '\n' ' ' )"; fi
if [ "$( cat "$TMP/m.5" )" = "-32602" ] && [ "$( cat "$TMP/m.6" )" = "-32602" ]; then ok "(M3) task:\"\" refuses -32602 on both verbs"
else no "(M3) task:\"\" answered '$( cat "$TMP/m.5" )' / '$( cat "$TMP/m.6" )', not -32602"; fi

[ $fail -eq 0 ] && echo "situgivencheck: ALL PASS" || echo "situgivencheck: FAILURES"
exit $fail
