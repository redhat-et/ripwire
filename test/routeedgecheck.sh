#!/usr/bin/env bash
# routeedgecheck.sh — the B6.3 HTTP-route / cross-service edge-kind gate.
#
#   test/routeedgecheck.sh                       # uses build/ripwire on test/routeedgefix
#   RIPWIRE_BIN=asan/ripwire test/routeedgecheck.sh
#
# Fixture test/routeedgefix/:
#   server/app.py      FastAPI: GET /users/{user_id} (get_user), POST /users (create_user),
#                       GET /orders/{order_id} (get_order); a deliberately AMBIGUOUS pair sharing one
#                       shape — GET /items/{item_id} (get_item_by_id) and GET /items/{name}
#                       (get_item_by_name); GET /unused (unused_handler, no caller anywhere).
#   server/express.js  Express: app.get('/widgets/:widgetId', getWidget).
#   client/client.ts   fetch/axios calls: loadUser -> /users/42 (template match), registerUser ->
#                       POST /users (exact match), loadOrder -> /orders/7 (template match),
#                       loadWidget -> /widgets/7 (cross-file JS server match), loadItem -> /items/42
#                       (the deliberately AMBIGUOUS case — must NOT match), loadNothing -> a path with
#                       no DEF (must stay unresolved), loadDynamic -> a template-literal path (a KNOWN
#                       non-detection — dynamic path strings are never guessed).
#
# Asserts, in BOTH invocation forms (single-root over test/routeedgefix, and multi-root over
# server+client as two separate roots — the cross-root evidence case requires):
#   (a) route DEF facts exist (the handler signatures appear in --for's <sigs>)
#   (b) route USE facts + the synthesized <route> edge, including a TEMPLATE-path match
#   (c) the deliberately ambiguous case produces NO edge (never a guess)
#   (d) an unresolved USE (no matching DEF) produces NO edge
#   (e) determinism x3 (byte-identical) + xmllint-clean output
#   (f) a route-free corpus (ripwire's OWN src/) is BYTE-IDENTICAL to a route-free baseline run — the
#       additive-only / G5 contract (no route detector ever perturbs a corpus with none).
# Exits non-zero on any failure.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"          # allow a repo-relative RIPWIRE_BIN
FIXTURE="$ROOT/test/routeedgefix"
SERVER="$FIXTURE/server"
CLIENT="$FIXTURE/client"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" routeedgecheck   # a binary that cannot run fails every arm: stop before them
echo "routeedgecheck: BIN=$BIN  FIXTURE=$FIXTURE"

# LB-A (relevance floor, r10 round): the query names the fixture's own route handlers. It used to be the
# bare word "test", on which every symbol in this fixture scores ZERO — the whole bundle (and therefore the
# <routes> block, which is scoped to the bundle's resolved surface) existed only as quota padding, and the
# floor correctly serves nothing for a query that matches nothing. This gate is about ROUTE-EDGE
# EXTRACTION, not about ranking, so it now asks a question the fixture can actually answer.
FORQ="load user order widget register item greet feedback send"
forDump(){ "$BIN" "$@" --for="$FORQ" --no-cache 2>/dev/null; }

# ---------------------------------------------------------------------------------------------------
# form 1: SINGLE ROOT (server + client under one crawl root)
# ---------------------------------------------------------------------------------------------------
echo "-- single-root form --"
SINGLE="$( forDump "$FIXTURE" )"

# (e) determinism x3 + xmllint
"$BIN" "$FIXTURE" --for="$FORQ" --no-cache >"$TMP/s1" 2>/dev/null
"$BIN" "$FIXTURE" --for="$FORQ" --no-cache >"$TMP/s2" 2>/dev/null
"$BIN" "$FIXTURE" --for="$FORQ" --no-cache >"$TMP/s3" 2>/dev/null
diff -q "$TMP/s1" "$TMP/s2" >/dev/null && diff -q "$TMP/s2" "$TMP/s3" >/dev/null \
  && ok "single-root: determinism x3 (byte-identical)" || no "single-root: non-deterministic output"
if printf '%s' "$SINGLE" | xmllint --noout - 2>/dev/null; then ok "single-root: xmllint-clean"; else no "single-root: xmllint failed"; fi

# (a) route DEF facts: the handler signatures are visible. Asked by the handlers' own names (#516 land): the
# broad FORQ above has 18 positive symbols since #448's wordless servers joined the fixture (a second get_user and
# get_user_route in wordless_flask.py), and the compact bundle shows signatures for its top 10 only, so app.py's
# get_user is listed by name there. Which rows a broad question ranks first is not this gate's subject.
DEFS="$( "$BIN" "$FIXTURE" --for="get_user getWidget" --no-cache 2>/dev/null )"
printf '%s' "$DEFS" | grep -q 'def get_user(user_id: int):' \
  && ok "single-root: route DEF fact (get_user signature present)" || no "single-root: get_user signature missing"
printf '%s' "$DEFS" | grep -q 'function getWidget(req, res)' \
  && ok "single-root: JS server route DEF fact (getWidget signature present)" || no "single-root: getWidget signature missing"

# (b) route USE facts + synthesized edges, including a TEMPLATE-path match
printf '%s' "$SINGLE" | grep -q '<route method="GET" path="/users/{user_id}" from="loadUser" to="get_user"/>' \
  && ok "single-root: template-path match GET /users/{user_id} loadUser->get_user" \
  || no "single-root: missing template-path edge loadUser->get_user"
printf '%s' "$SINGLE" | grep -q '<route method="POST" path="/users" from="registerUser" to="create_user"/>' \
  && ok "single-root: exact-literal match POST /users registerUser->create_user" \
  || no "single-root: missing exact-literal edge registerUser->create_user"
printf '%s' "$SINGLE" | grep -q '<route method="GET" path="/orders/{order_id}" from="loadOrder" to="get_order"/>' \
  && ok "single-root: template-path match GET /orders/{order_id} loadOrder->get_order" \
  || no "single-root: missing template-path edge loadOrder->get_order"
printf '%s' "$SINGLE" | grep -q '<route method="GET" path="/widgets/:widgetId" from="loadWidget" to="getWidget"/>' \
  && ok "single-root: JS-server/JS-client cross-file match GET /widgets/:widgetId loadWidget->getWidget" \
  || no "single-root: missing cross-file JS edge loadWidget->getWidget"

# (#448) framework-word-free registrars: the tags capture, not the old text gate, registers them
printf '%s' "$SINGLE" | grep -q '<route method="GET" path="/greet/:name" from="loadGreeting" to="getGreeting"/>' \
  && ok "(#448) wordless Hono TS registrar: GET /greet/:name loadGreeting->getGreeting" \
  || no "(#448) missing wordless Hono edge loadGreeting->getGreeting"
printf '%s' "$SINGLE" | grep -q '<route method="POST" path="/feedback" from="sendFeedback" to="submitFeedback"/>' \
  && ok "(#448) wordless Koa JS registrar: POST /feedback sendFeedback->submitFeedback" \
  || no "(#448) missing wordless Koa edge sendFeedback->submitFeedback"

# (#942 CodeRabbit) a generic receiver name decides by its BINDING: `const http = express()` registers, and a
# parenthesized handler `( pingHandler )` is still a handler
printf '%s' "$SINGLE" | grep -q '<route method="GET" path="/health" from="loadHealth" to="getHealth"/>' \
  && ok "(#942) generic receiver bound to express(): GET /health loadHealth->getHealth" \
  || no "(#942) missing edge loadHealth->getHealth (http = express(); http.get registers nothing)"
printf '%s' "$SINGLE" | grep -q '<route method="POST" path="/ping" from="sendPing" to="pingHandler"/>' \
  && ok "(#942) parenthesized handler: POST /ping sendPing->pingHandler" \
  || no "(#942) missing edge sendPing->pingHandler (a parenthesized handler was dropped)"

# (#448, #942) NEAR-MISSES, seen two ways. (1) EDGES: client.ts fetches every near-miss path, so a false
# registration with a handler the file defines shows up as an edge. (2) DEFS: an edge needs a handler NAME, so a
# false registration of `settings.get('/defaults', 'fallback')` (no name) is invisible to (1); these rows count the
# route DEFs themselves (RIPWIRE_STATS `[mem] family routeDefs size=`) on a one-file root. Each DEF row runs a CONTROL
# copy whose receiver is a router (`express()`) and whose handlers are functions: the control must register, so a
# probe that sees nothing FAILS instead of passing a zero. The positive row's control swaps the binding the other way
# (`= require('http')`), so the same name with a client binding must register nothing.
for p in /defaults /cached /status; do
  printf '%s' "$SINGLE" | grep -q "path=\"$p\"" \
    && no "(#448/#942) near-miss $p registered a route (an edge reached it)" \
    || ok "(#448/#942) near-miss $p: no edge"
done
defsIn(){ # FILE [SED-EXPR] -> the route DEF count of that one file (copied, sed-rewritten when given); "" on a failed run
  local d; d="$( mktemp -d "$TMP/nm.XXXXXX" )"
  if [ -n "${2:-}" ]; then sed "$2" "$1" >"$d/$( basename "$1" )"; else cp "$1" "$d/"; fi
  ( cd "$d" && RIPWIRE_STATS=1 "$BIN" . --no-cache >/dev/null 2>"$d.err" </dev/null )   # status: the [mem] line is the verdict; a failed run prints none and the row FAILs
  grep -o '\[mem\] family routeDefs size=[0-9]*' "$d.err" | sed 's/.*size=//'
}
defsRow(){ # LABEL FILE WANT CONTROL-SED CONTROL-WANT
  local got ctl; got="$( defsIn "$2" )"; ctl="$( defsIn "$2" "$4" )"
  if [ "$ctl" != "$5" ]; then no "$1: control saw '$ctl' route DEFs, want $5 — the row's premise failed"
  elif [ "$got" = "$3" ]; then ok "$1: $got route DEFs (control $ctl)"
  else no "$1: $got route DEFs, want $3 (control $ctl)"; fi
}
defsRow "(#448) nearmiss.js: Map lookups register nothing" "$SERVER/nearmiss.js" 0 \
  "s/new Map()/express()/; s/'fallback'/readSetting/" 2
defsRow "(#942) nearmiss_client.js: axios and http = require('http') register nothing" "$SERVER/nearmiss_client.js" 0 \
  "s/require('http')/express()/" 1
defsRow "(#942) generic_receiver.js: http = express() registers both routes" "$SERVER/generic_receiver.js" 2 \
  "s/= express()/= require('http')/" 0
# (#964/#966 CodeRabbit) the binding is the one that reaches the call: an exported declaration counts, a client
# INSTANCE (`axios.create()`) never registers whatever its name, and a parameter shadows an outer declaration both ways
defsRow "(#964) exported_receiver.js: export const http = express() registers" "$SERVER/exported_receiver.js" 1 \
  "s/= express()/= require('http')/" 0
defsRow "(#964) client_instance.js: api = axios.create() registers nothing" "$SERVER/client_instance.js" 0 \
  "s/axios.create()/require('express')()/" 1
defsRow "(#966) shadow_client.js: a parameter http shadows the outer express(): only /outer" "$SERVER/shadow_client.js" 1 \
  "s/configure(http)/configure(other)/" 2
defsRow "(#966) shadow_store.js: a parameter cache shadows the outer new Map(): /mounted registers" "$SERVER/shadow_store.js" 1 \
  "s/mount(cache)/mount(other)/" 0

# (c) the deliberately AMBIGUOUS case (loadItem -> /items/42, matches BOTH item DEFs) — NO edge
printf '%s' "$SINGLE" | grep -q 'to="get_item_by_id"' \
  && no "single-root: ambiguous case wrongly resolved to get_item_by_id" \
  || ok "single-root: ambiguous case (loadItem) produced NO edge to get_item_by_id"
printf '%s' "$SINGLE" | grep -q 'to="get_item_by_name"' \
  && no "single-root: ambiguous case wrongly resolved to get_item_by_name" \
  || ok "single-root: ambiguous case (loadItem) produced NO edge to get_item_by_name"

# (d) unresolved USE (loadNothing -> a path with no DEF) — NO edge, never a guess
printf '%s' "$SINGLE" | grep -q 'does-not-exist' \
  && no "single-root: unresolved USE wrongly appears in a route edge" \
  || ok "single-root: unresolved USE (loadNothing) produced NO edge"

# unused DEF (no caller) and the dynamic template-literal USE (a KNOWN non-detection) both correctly
# produce no edge — same "from"/"to" absence check, folded into the count below.
EDGECOUNT="$( printf '%s' "$SINGLE" | grep -o '<route ' | wc -l | tr -d ' ' )"
[ "$EDGECOUNT" = "8" ] && ok "single-root: exactly 8 synthesized edges (no more, no fewer)" \
  || no "single-root: expected 8 route edges, got $EDGECOUNT"

# ---------------------------------------------------------------------------------------------------
# form 2: MULTI-ROOT (server and client as two SEPARATE roots — the cross-root evidence case)
# ---------------------------------------------------------------------------------------------------
echo "-- multi-root form --"
MULTI="$( forDump "$SERVER" "$CLIENT" )"

"$BIN" "$SERVER" "$CLIENT" --for="$FORQ" --no-cache >"$TMP/m1" 2>/dev/null
"$BIN" "$SERVER" "$CLIENT" --for="$FORQ" --no-cache >"$TMP/m2" 2>/dev/null
"$BIN" "$SERVER" "$CLIENT" --for="$FORQ" --no-cache >"$TMP/m3" 2>/dev/null
diff -q "$TMP/m1" "$TMP/m2" >/dev/null && diff -q "$TMP/m2" "$TMP/m3" >/dev/null \
  && ok "multi-root: determinism x3 (byte-identical)" || no "multi-root: non-deterministic output"
if printf '%s' "$MULTI" | xmllint --noout - 2>/dev/null; then ok "multi-root: xmllint-clean"; else no "multi-root: xmllint failed"; fi

printf '%s' "$MULTI" | grep -q '<route method="GET" path="/users/{user_id}" from="loadUser" to="get_user"/>' \
  && ok "multi-root: cross-root template-path match GET /users/{user_id} loadUser->get_user" \
  || no "multi-root: missing cross-root edge loadUser->get_user"
printf '%s' "$MULTI" | grep -q '<route method="POST" path="/users" from="registerUser" to="create_user"/>' \
  && ok "multi-root: cross-root exact-literal match POST /users registerUser->create_user" \
  || no "multi-root: missing cross-root edge registerUser->create_user"
printf '%s' "$MULTI" | grep -q '<route method="GET" path="/orders/{order_id}" from="loadOrder" to="get_order"/>' \
  && ok "multi-root: cross-root template-path match GET /orders/{order_id} loadOrder->get_order" \
  || no "multi-root: missing cross-root edge loadOrder->get_order"
printf '%s' "$MULTI" | grep -q '<route method="GET" path="/widgets/:widgetId" from="loadWidget" to="getWidget"/>' \
  && ok "multi-root: cross-root match GET /widgets/:widgetId loadWidget->getWidget" \
  || no "multi-root: missing cross-root edge loadWidget->getWidget"

printf '%s' "$MULTI" | grep -q 'to="get_item_by_id"' \
  && no "multi-root: ambiguous case wrongly resolved to get_item_by_id" \
  || ok "multi-root: ambiguous case (loadItem) produced NO edge to get_item_by_id"
printf '%s' "$MULTI" | grep -q 'to="get_item_by_name"' \
  && no "multi-root: ambiguous case wrongly resolved to get_item_by_name" \
  || ok "multi-root: ambiguous case (loadItem) produced NO edge to get_item_by_name"
printf '%s' "$MULTI" | grep -q 'does-not-exist' \
  && no "multi-root: unresolved USE wrongly appears in a route edge" \
  || ok "multi-root: unresolved USE (loadNothing) produced NO edge"

MEDGECOUNT="$( printf '%s' "$MULTI" | grep -o '<route ' | wc -l | tr -d ' ' )"
[ "$MEDGECOUNT" = "8" ] && ok "multi-root: exactly 8 synthesized edges (no more, no fewer)" \
  || no "multi-root: expected 8 route edges, got $MEDGECOUNT"

# ---------------------------------------------------------------------------------------------------
# (f) additive-only / G5: a route-free corpus is BYTE-IDENTICAL whether or not the B6.3 detectors ran.
#     ripwire's own src/ (pure C++/headers) has zero routes — its default map is not the --for/--around
#     path this feature touches, so this checks the cheapest reliable proxy: two back-to-back --no-cache
#     runs agree, AND neither run's default map contains a <routes> tag (the block is additive-only,
#     gated on g.routeEdges non-empty — G5 never fires on a route-free tree).
# ---------------------------------------------------------------------------------------------------
echo "-- additive-only (route-free corpus) --"
"$BIN" "$ROOT/src" --no-cache >"$TMP/src1" 2>/dev/null
"$BIN" "$ROOT/src" --no-cache >"$TMP/src2" 2>/dev/null
diff -q "$TMP/src1" "$TMP/src2" >/dev/null && ok "additive-only: ripwire's own src/ default map is deterministic" \
  || no "additive-only: src/ default map is non-deterministic"
grep -q '<routes>' "$TMP/src1" && no "additive-only: <routes> leaked into a route-free corpus's default map" \
  || ok "additive-only: no <routes> tag on a route-free corpus"

echo
[ "$fail" = "0" ] && { echo "routeedgecheck: ALL PASS"; exit 0; } || { echo "routeedgecheck: FAILURES"; exit 1; }
