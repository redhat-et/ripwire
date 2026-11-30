#!/usr/bin/env bash
# dirdefaultcheck.sh — a flag with no <dir> runs on the current directory (S5 DIR-DEFAULT, owner 2026-11-30).
#
# Six of 211 agent sessions opened with `ripwire --defs=X` or `ripwire --callers=X` and got the 373 B
# "no <dir> given" refusal back, then spent a second call on `ripwire . --defs=X`. The tool knew the
# answer the agent meant; it now gives it. What must NOT move:
#   - bare `ripwire` (no argument at all) still prints the short usage, exit 1;
#   - an explicit <dir> (or several, or a git URL) is the root, whatever the cwd is;
#   - a cwd that is a home or system directory is still refused as an implicit root (#350 layer 1,
#     test/memguardcheck.sh (A1)/(A2) own that arm);
#   - --listen still needs a root somebody typed (a network server pins one workspace), and --mcp / --lsp /
#     the skill scan still run root-free (test/guardmsgcheck.sh owns their refusals and the --mcp default).
#
# Arms:
#   (A) EQUALITY. For each sampled argv, `ripwire ARGV` and `ripwire . ARGV`, both run from the fixture dir,
#       agree byte for byte on stdout, on stderr and on the exit code — and the answer is live (exit 0, names
#       the fixture symbol), so two refusals cannot agree their way to a pass (empty-equals-agreement).
#   (B) EXPLICIT WINS. Run from fixture B, `ripwire <A> --defs=alpha_only` answers from A, and the same argv
#       without <A> answers from B — the two outputs differ (the contrast that keeps (A) honest).
#   (C) PREMISE. Bare `ripwire` in the fixture dir: exit 1, 'no <dir> given' on stderr, empty stdout.
#   (D) --listen with no root is still refused with its own message (and does not start a server).
# Every arm counts what it saw and FAILs on zero (#607).
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "dirdefaultcheck: no ripwire binary at $BIN"; exit 2; }
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
echo "dirdefaultcheck: BIN=$BIN"

# Two fixtures OUTSIDE the checkout (never write into it — pargates samples `git status`). The outputs go to a
# third directory, so no run writes into the tree another run crawls.
A="$TMP/a"; B="$TMP/b"; OUT="$TMP/out"; mkdir -p "$A" "$B" "$OUT"
printf 'int alpha_leaf( int x ) { return x + 1; }\nint alpha_mid( int x ) { return alpha_leaf( x ) * 2; }\nint alpha_top( void ) { return alpha_mid( 3 ); }\nint alpha_only( void ) { return 0; }\n' >"$A/a.c"
printf 'int beta_leaf( int x ) { return x - 1; }\nint beta_top( void ) { return beta_leaf( 4 ); }\nint alpha_only( int y ) { return beta_leaf( y ); }\n' >"$B/b.c"

# ── (A) no <dir> == `.` ───────────────────────────────────────────────────────────────────────────────
# --no-cache on both sides: one run must never be measured through the other's cache (CONTRIBUTING §6.12).
seen=0; same=0
while IFS= read -r line; do
    [ -n "$line" ] || continue
    eval "set -- $line"
    seen=$(( seen + 1 ))
    ( cd "$A" && "$BIN" "$@" --no-cache >"$OUT/d.out" 2>"$OUT/d.err" ); drc=$?
    ( cd "$A" && "$BIN" . "$@" --no-cache >"$OUT/e.out" 2>"$OUT/e.err" ); erc=$?
    if [ "$erc" != 0 ] || ! grep -q 'alpha_' "$OUT/e.out"; then
        no "(A) premise: \`ripwire . $line\` is not a live answer (rc=$erc) — the equality below would prove nothing"
    elif [ "$drc" = "$erc" ] && cmp -s "$OUT/d.out" "$OUT/e.out" && cmp -s "$OUT/d.err" "$OUT/e.err"; then
        same=$(( same + 1 ))
    else
        no "(A) \`ripwire $line\` (rc=$drc, $( wc -c <"$OUT/d.out" | tr -d ' ' ) B) != \`ripwire . $line\` (rc=$erc, $( wc -c <"$OUT/e.out" | tr -d ' ' ) B); stderr: $( head -1 "$OUT/d.err" | head -c 160 )"
    fi
done <<'ARGVS'
--defs=alpha_mid
--callers=alpha_leaf
--callees=alpha_top
--impact=alpha_leaf
--uses=alpha_leaf
--expand=alpha_mid
--grep=alpha_leaf
'--for=who calls alpha_leaf'
--around=alpha_mid
--path=alpha_top,alpha_leaf
--top-k=3
--legend=compact --callers=alpha_mid
ARGVS
if [ "$seen" -ge 10 ] && [ "$same" = "$seen" ]; then
    ok "(A) $same/$seen argvs: no <dir> answers byte-identically to \`.\` (stdout, stderr, exit code)"
elif [ "$seen" -lt 10 ]; then
    no "(A) presence guard: only $seen argvs ran — the sample list broke"
fi

# ── (B) an explicit <dir> is the root, whatever the cwd ──────────────────────────────────────────────────
( cd "$B" && "$BIN" "$A" --defs=alpha_only --no-cache >"$OUT/x.out" 2>/dev/null ); xrc=$?
( cd "$B" && "$BIN" --defs=alpha_only --no-cache >"$OUT/y.out" 2>/dev/null ); yrc=$?
if [ "$xrc" = 0 ] && [ "$yrc" = 0 ] && grep -q 'a\.c' "$OUT/x.out" && ! grep -q 'b\.c' "$OUT/x.out" \
   && grep -q 'b\.c' "$OUT/y.out" && ! grep -q 'a\.c' "$OUT/y.out"; then
    ok "(B) from cwd B: \`ripwire <A> --defs=alpha_only\` answers from a.c, \`ripwire --defs=alpha_only\` from b.c"
else
    no "(B) explicit-vs-default root: rc=$xrc/$yrc; explicit: $( head -c 200 "$OUT/x.out" ) | default: $( head -c 200 "$OUT/y.out" )"
fi

# ── (C) bare `ripwire` still prints usage ────────────────────────────────────────────────────────────────
( cd "$A" && "$BIN" </dev/null >"$OUT/u.out" 2>"$OUT/u.err" ); urc=$?
if [ "$urc" = 1 ] && grep -qF 'no <dir> given' "$OUT/u.err" && grep -qF -- '--help' "$OUT/u.err" && [ ! -s "$OUT/u.out" ]; then
    ok "(C) bare \`ripwire\`: exit 1, the short usage on stderr ($( wc -c <"$OUT/u.err" | tr -d ' ' ) B), empty stdout"
else
    no "(C) bare \`ripwire\`: rc=$urc stdout=$( wc -c <"$OUT/u.out" | tr -d ' ' ) B stderr: $( head -c 200 "$OUT/u.err" )"
fi

# ── (D) --listen keeps its explicit-root rule ────────────────────────────────────────────────────────────
# A defaulted root here would START a server, so the run is bounded: perl's alarm turns a hang into a FAIL.
( cd "$A" && perl -e 'alarm 20; exec @ARGV' "$BIN" --listen=127.0.0.1:0 </dev/null >"$OUT/l.out" 2>"$OUT/l.err" ); lrc=$?
if [ "$lrc" != 0 ] && [ "$lrc" != 142 ] && grep -qF 'serves ONE workspace fixed at startup' "$OUT/l.err"; then
    ok "(D) --listen with no <dir> is refused with its own message (exit $lrc), not defaulted to the cwd"
else
    no "(D) --listen with no <dir>: rc=$lrc stderr: $( head -c 200 "$OUT/l.err" )"
fi

[ "$fail" = 0 ] && echo "ALL PASS" || echo "FAILURES ABOVE"
exit $fail
