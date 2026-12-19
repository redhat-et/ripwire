#!/usr/bin/env bash
# fortracepincheck.sh — RIPWIRE_FOR_TRACE=K (opt-in, src/fortracepin.h): a --for task that carries a stack trace, sanitizer report
# or compiler error has its frames mapped the way --from-trace maps them (tracein::extractFrames -> partitionTraceFrames -> the
# served order, innermost first), and up to K of those suspects lead the final order, after stage 2 and before --given.
#
# WHY. Lane 9 (2026-12-18) replayed the arm-H agents' queries: on the 61 trace-shaped issues, the agent's text plus the issue's
# verbatim frame lines gave fn@10 +8.2 [0.0, +16.4]. This pass is the binary-side form of that recovery: the frames are read
# from the task the caller sent, whatever else it holds.
#
# WHAT THIS GATE ASSERTS, on a three-file C fixture (an ASan report: a format the lens-rank literal lift does not read) written below:
#   (P0) premise: with the pass off, the innermost frame's function is NOT row 1 (a prose decoy leads), so (B) measures a pin;
#   (B)  RIPWIRE_FOR_TRACE=3: the innermost frame's function is r=1, the next frame's is r=2; the root carries trace_pin="2" and
#        the answer's own header note defines it (present-only, as mention_anchored= is);
#   (K)  RIPWIRE_FOR_TRACE=1: exactly one suspect is pinned (r=1 innermost; the note says 1, trace_pin="1");
#   (C)  pass off: no note and no trace_pin= anywhere in the answer;
#   (N)  a task with NO trace is byte-identical with the pass on and off: default, --format=candidates, --json, --legend=compact,
#        --legend=full, --pack-task — the opt-in never moves a non-trace answer;
#   (S)  a single generic path:line mention is not a trace: byte-identical on and off;
#   (M)  malformed values ("", 0, 9, x, 3x) are off: byte-identical to unset on the trace task;
#   (D)  deterministic: the pass on, the same call twice, byte-identical;
#   (W)  the pass-on default and full-legend answers are well-formed XML.
#
# Usage:  bash test/fortracepincheck.sh [BIN]   |   RIPWIRE_BIN=build/ripwire bash test/fortracepincheck.sh
# Exits non-zero on any failure.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
echo "fortracepincheck: BIN=$BIN"

TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
FX="$TMP/fx"; mkdir -p "$FX/pkg"
cat >"$FX/pkg/app.c" <<'EOF2'
int encode_payload(const char* doc);
int handle_request(const char* doc)
{
    return encode_payload(doc);
}
EOF2
cat >"$FX/pkg/codec.c" <<'EOF2'
int encode_payload(const char* doc)
{
    char buf[4]; buf[8] = doc[0];
    return buf[0];
}
int decode_payload(const char* raw) { return raw[0]; }
EOF2
cat >"$FX/pkg/store.c" <<'EOF2'
/* Save a document: the store writes the saved document, and saving a document twice keeps the latest saved document. */
struct store;
void store_write(struct store* s, const char* document);
/* save the document to the document store; a saved document is written once per save */
int save_document(const char* document, struct store* store)
{
    store_write(store, document);
    return 0;
}
/* load the saved document back from the document store */
const char* load_document(struct store* store) { return 0; }
EOF2

TRACE_TASK='Saving a document crashes the document store

When I save a document, saving fails and the saved document is lost.

==4242==ERROR: AddressSanitizer: stack-buffer-overflow on address 0x7ffd
WRITE of size 1 at 0x7ffd thread T0
    #0 0x55d1c2 in encode_payload /home/user/proj/pkg/codec.c:3:31
    #1 0x55d1d9 in handle_request /home/user/proj/pkg/app.c:4:12
    #2 0x55d201 in main /home/user/proj/main.c:9:5'
PLAIN_TASK='Saving a document crashes the document store when the saved document is large; the save path should keep the document'
SINGLE_TASK='Saving a document fails; the raise is at pkg/codec.py:2 when the document is saved'

run(){ # run ENVVAL ARGS... (ENVVAL "-" = unset)
    local v="$1"; shift
    if [ "$v" = "-" ]; then ( cd "$FX" && env -u RIPWIRE_FOR_TRACE "$BIN" . "$@" 2>/dev/null )
    else ( cd "$FX" && RIPWIRE_FOR_TRACE="$v" "$BIN" . "$@" 2>/dev/null ); fi
}
rowname(){ # rowname R <candidates-xml-file>
    grep -o "<cand r=\"$1\"[^>]*" "$2" | head -1 | sed -n 's/.* n="\([^"]*\)".*/\1/p'
}

# warm the cache once so every later call reads the same index
run - --for="warm" --format=candidates >/dev/null

# (P0) premise
run - --for="$TRACE_TASK" --format=candidates --top-k=20 >"$TMP/off.c"
r1off="$( rowname 1 "$TMP/off.c" )"
if [ -n "$r1off" ] && [ "$r1off" != "encode_payload" ]; then ok "P0 pass off: r=1 is '$r1off', not the innermost frame"
else no "P0 premise: pass off already has r=1='$r1off' (the fixture no longer separates a pin from the plain order)"; fi

# (B) K=3
run 3 --for="$TRACE_TASK" --format=candidates --top-k=20 >"$TMP/on3.c"
r1="$( rowname 1 "$TMP/on3.c" )"; r2="$( rowname 2 "$TMP/on3.c" )"
if [ "$r1" = "encode_payload" ]; then
    ok "B K=3: r=1 is the innermost frame (encode_payload)"
else
    no "B K=3: r=1='$r1', want encode_payload"
fi
if [ "$r2" = "handle_request" ]; then
    ok "B K=3: r=2 is the next frame (handle_request)"
else
    no "B K=3: r=2='$r2', want handle_request"
fi
run 3 --for="$TRACE_TASK" >"$TMP/on3.x"
if grep -q 'trace anchor: 2 of 2 in-corpus frame suspects' "$TMP/on3.x"; then ok "B K=3: the header note discloses the pin (2 of 2)"
else no "B K=3: no 'trace anchor: 2 of 2 …' disclosure in the default answer"; fi
root="$( grep -o '^<ctx [^>]*>' "$TMP/on3.x" | head -1 )"
case "$root" in *' trace_pin="2"'*) ok "B the root carries trace_pin=\"2\"" ;; *) no "B the root has no trace_pin=\"2\"" ;; esac
if grep -q 'trace_pin= on the root repeats the pinned count' "$TMP/on3.x"; then
    ok "B the answer's own note defines trace_pin="
else
    no "B trace_pin= is emitted without its definition"
fi

# (K) K=1
run 1 --for="$TRACE_TASK" --format=candidates --top-k=20 >"$TMP/on1.c"
if [ "$( rowname 1 "$TMP/on1.c" )" = "encode_payload" ]; then
    ok "K K=1: r=1 innermost"
else
    no "K K=1: r=1='$( rowname 1 "$TMP/on1.c" )'"
fi
run 1 --for="$TRACE_TASK" >"$TMP/on1.x"
if grep -q 'trace anchor: 1 of 2 in-corpus frame suspects' "$TMP/on1.x"; then
    ok "K K=1: the note says 1 of 2"
else
    no "K K=1: no 'trace anchor: 1 of 2' note"
fi
if grep -o '^<ctx [^>]*>' "$TMP/on1.x" | grep -q ' trace_pin="1"'; then
    ok "K K=1: trace_pin=\"1\""
else
    no "K K=1: no trace_pin=\"1\" on the root"
fi

# (C) off: no disclosure
run - --for="$TRACE_TASK" >"$TMP/off.x"
grep -q 'trace anchor\|trace_pin=' "$TMP/off.x" && no "C pass off still discloses a trace anchor" || ok "C pass off: no trace-anchor note, no trace_pin="

# (N) non-trace task: byte-identical on/off over several postures
for args in "" "--format=candidates --top-k=50" "--json" "--legend=compact" "--legend=full"; do
    # shellcheck disable=SC2086
    run - --for="$PLAIN_TASK" $args >"$TMP/n.off"; run 3 --for="$PLAIN_TASK" $args >"$TMP/n.on"
    if cmp -s "$TMP/n.off" "$TMP/n.on"; then
        ok "N non-trace byte-identical [${args:-default}]"
    else
        no "N non-trace answer moved [${args:-default}]"
    fi
done
run - --pack-task="$PLAIN_TASK" >"$TMP/p.off"; run 3 --pack-task="$PLAIN_TASK" >"$TMP/p.on"
if cmp -s "$TMP/p.off" "$TMP/p.on"; then
    ok "N non-trace byte-identical [--pack-task]"
else
    no "N non-trace --pack-task moved"
fi

# (S) one generic path:line mention is not a trace
run - --for="$SINGLE_TASK" >"$TMP/s.off"; run 3 --for="$SINGLE_TASK" >"$TMP/s.on"
if cmp -s "$TMP/s.off" "$TMP/s.on"; then
    ok "S a single path:line mention is not a trace (byte-identical)"
else
    no "S a single path:line mention moved the answer"
fi

# (M) malformed values are off
for v in "" 0 9 x 3x; do
    run "$v" --for="$TRACE_TASK" --format=candidates --top-k=20 >"$TMP/m.c"
    if cmp -s "$TMP/off.c" "$TMP/m.c"; then
        ok "M RIPWIRE_FOR_TRACE='$v' is off"
    else
        no "M RIPWIRE_FOR_TRACE='$v' moved the answer"
    fi
done

# (D) deterministic
run 3 --for="$TRACE_TASK" >"$TMP/d2.x"
if cmp -s "$TMP/on3.x" "$TMP/d2.x"; then
    ok "D pass on: two runs byte-identical"
else
    no "D pass on: two runs differ"
fi

# (W) well-formed
if command -v xmllint >/dev/null 2>&1; then
    if xmllint --noout "$TMP/on3.x" 2>/dev/null; then
        ok "W pass-on default answer is well-formed"
    else
        no "W pass-on default answer is not well-formed"
    fi
    run 3 --for="$TRACE_TASK" --legend=full >"$TMP/w.x"
    if xmllint --noout "$TMP/w.x" 2>/dev/null; then
        ok "W pass-on full-legend answer is well-formed"
    else
        no "W pass-on full-legend answer is not well-formed"
    fi
else
    echo "  SKIP  W (no xmllint)"
fi

[ "$fail" -eq 0 ] && echo "fortracepincheck: PASS" || echo "fortracepincheck: FAIL"
exit "$fail"
