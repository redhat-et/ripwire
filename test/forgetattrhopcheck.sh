#!/usr/bin/env bash
# forgetattrhopcheck.sh — the PYTHON `__getattr__` HOP on a row of a compact-route --for answer (card XF #4 GETATTR-HOP;
# src/forgetattrhop.h, plus the pointer carry in src/forfilesyms.h tailPointerText).
#
# THE CONTRACT THIS PINS (arms tagged [P] are RED on origin/main's binary 9c53d4283; [G] arms hold on both binaries):
#   WHAT     a row the answer already prints that names a Python `__getattr__` WITH A BODY gains ga="a,b,…" — the callee names the
#            index resolved from it, then the same-file definitions its body mentions as a whole word — and ga_more="N" (names not
#            listed: cut by the cap of 4, already on the row, or unspellable). Posture: mem='s (compact route, XML, default regime).
#   NOT ON   a `__getattr__` that is a VARIABLE, not a definition (django's new_method_proxy shape); a definition whose text the
#            answer already serves; a non-Python one; a row naming none.
#   CARRY    a demoted row's pointer (<t p= sym= r= ptr=/>) keeps ga=: the pointer still names that very symbol.
# Arms:
#   A1 [P] module-level __getattr__: ga="name_to_path,_LAZY_CACHE" — the resolved callee first, then the same-file name the body
#          reads (and no ga_more=: nothing was cut)
#   A2 [P] a class's __getattr__: ga="DEFAULTS,given" — no callee at all, both names from the body (declaration-line order)
#   A3 [P] the CAP: a body mentioning six same-file tables lists four and says ga_more="2"
#   B1 [G] `__getattr__ = partial(...)` is a variable: its row carries no ga= (the row IS printed — non-vacuous)
#   B2 [G] the fold serves the __getattr__ body: no ga=
#   F1 [G] RIPWIRE_NO_GETATTR_HOP=1: none, no clause, prefix identity (compact and full legends)
#   F2 [G] --json carries no ga key (a live answer holding the row)
#   L1 [P] the clause rides in both dialects when a row carries ga=; L2 [G] absent when none does
#   X1 [G] determinism   X2 [G] xmllint well-formed
set -u
# θ5 (src/forpages.h): this gate reads the FULL page-1 legend of a default --for answer; the default's core legend is pinned by
# test/corelegendcheck.sh, so the full legend is switched back on here.
export RIPWIRE_NO_CORE_LEGEND=1
# FMT2 (src/forrowlines.h): the default answer serves its <sigs>/<tail> rows as text lines in one CDATA (test/rowlinescheck.sh pins
# the form). This gate reads those rows as ELEMENTS, so the line form is off here.
export RIPWIRE_NO_ROWLINES=1
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
unset RIPWIRE_NO_GETATTR_HOP RIPWIRE_NO_MEMBER_NAMES RIPWIRE_NO_CTOR_HOP RIPWIRE_NO_INIT_SLOTS RIPWIRE_NO_BODY_FOLD RIPWIRE_NO_BODY_SLOT
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
export RIPWIRE_THETA11=0   # THETA11-FLIP: L1 reads the document's first comment as the legend that defines ga_more=; the question-sites comment comes first otherwise (pinned by test/forqsitescheck.sh)
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
echo "forgetattrhopcheck: BIN=$BIN"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
command -v python3 >/dev/null 2>&1 || { echo "python3 required"; exit 2; }
FIX="$ROOT/test/getattrhopfix"
for d in mod cls cap novar; do [ -d "$FIX/$d" ] || { echo "fixture $FIX/$d missing"; exit 2; }; done
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
export HOME="$TMP/home"; mkdir -p "$HOME"
Q_MOD="how is the Button attribute imported on demand?"
Q_CLS="where does the effective frozen setting come from?"
Q_CAP="where does one setting come from?"
Q_VAR="how is an attribute read through the proxy module?"

# run NAME ROOT [ENV=V ...] -- ARGS... : one answer into $TMP/NAME.xml, a fresh cache per run, cwd = the fixture root
run(){
    local name="$1" root="$2"; shift 2
    local envs=()
    while [ "$#" -gt 0 ] && [ "$1" != "--" ]; do envs+=( "$1" ); shift; done
    shift
    ( cd "$root" || exit 1; env ${envs[@]+"${envs[@]}"} "$BIN" "$root" "$@" --cache="$TMP/$name.cache" >"$TMP/$name.xml" 2>"$TMP/$name.err" ) \
        || no "$name: ripwire exited non-zero ($( head -c 200 "$TMP/$name.err" | tr '\n' ' ' ))"
}

cat > "$TMP/chk.py" <<'PY'
import html, json, re, sys
cmd, args = sys.argv[1], sys.argv[2:]
def load(p): return open(p, "rb").read().decode("utf-8", "replace")
def rows(t): return re.findall(r'<[dt] [^>]*>', t)
def attr(r, a):
    m = re.search(r'\b%s="([^"]*)"' % a, r or "")
    return html.unescape(m.group(1)) if m else None
def named(t, name):   # the row whose n= or sym= names `name` (a sym= list is split)
    for r in rows(t):
        v = attr(r, "n") or attr(r, "sym") or ""
        if name in [x.strip() for x in v.split(",")]: return r
    return None
if cmd == "hop":       # FILE NAME GA [MORE]
    r = named(load(args[0]), args[1])
    if r is None: print("no row names %s" % args[1]); sys.exit(1)
    got = (attr(r, "ga"), attr(r, "ga_more"))
    if got != (args[2], args[3] if len(args) > 3 else None): print("got %r on %s" % (got, r)); sys.exit(1)
elif cmd == "none":    # FILE NAME: a row names NAME (non-vacuous) and no row in the answer carries ga=
    t = load(args[0])
    if named(t, args[1]) is None: print("no row names %s (vacuous)" % args[1]); sys.exit(1)
    if " ga=" in t: print("ga= present"); sys.exit(1)
elif cmd == "jsonnone":  # FILE ROW PREFIX: a LIVE --json answer (parses; sigs[] holds ROW) with no key starting with PREFIX
    try: d = json.loads(load(args[0]))
    except ValueError as e: print("not JSON: %s" % e); sys.exit(1)
    if not any(isinstance(x, dict) and x.get("n") == args[1] for x in d.get("sigs", [])): print("sigs[] holds no row %s (vacuous)" % args[1]); sys.exit(1)
    def keys(x):
        if isinstance(x, dict):
            for k, v in x.items():
                yield k
                yield from keys(v)
        elif isinstance(x, list):
            for v in x: yield from keys(v)
    bad = sorted({k for k in keys(d) if k.startswith(args[2])})
    if bad: print("JSON keys %r" % bad); sys.exit(1)
elif cmd == "clause":  # FILE 0|1
    t = load(args[0]); has = "t ga= a Python __getattr__" in t or "; ga= on a pointer row naming a Python __getattr__" in t
    if has != (args[1] == "1"): print("clause present=%s" % has); sys.exit(1)
    if has and "ga_more=" not in t.split("-->")[0]: print("clause does not define ga_more="); sys.exit(1)
elif cmd == "prefix":  # ON OFF
    on, off = load(args[0]), load(args[1])
    on = re.sub(r' ga="[^"]*"( ga_more="\d+")?', "", on)
    on = re.sub(r"; t ga= a Python __getattr__[^;]*?ga_more= cut", "", on)
    on = re.sub(r"; ga= on a pointer row naming a Python __getattr__[^;]*?resolves to one", "", on)
    mask = lambda s: re.sub(r'(est_tokens|budget_bytes|withheld_bytes)="\d+"', r'\1=""', s)
    if mask(on) != mask(off): print("the answer changed beyond ga=/ga_more="); sys.exit(1)
PY
chk(){ python3 "$TMP/chk.py" "$@"; }

run a1  "$FIX/mod"   RIPWIRE_NO_BODY_FOLD=1 -- "--for=$Q_MOD"
run a1f "$FIX/mod"   RIPWIRE_NO_BODY_FOLD=1 -- "--for=$Q_MOD" --legend=full
run a2  "$FIX/cls"   RIPWIRE_NO_BODY_FOLD=1 -- "--for=$Q_CLS"
run a3  "$FIX/cap"   RIPWIRE_NO_BODY_FOLD=1 -- "--for=$Q_CAP"
run b1  "$FIX/novar" RIPWIRE_NO_BODY_FOLD=1 -- "--for=$Q_VAR"
run b2  "$FIX/mod"   -- "--for=$Q_MOD"
run f1  "$FIX/mod"   RIPWIRE_NO_BODY_FOLD=1 RIPWIRE_NO_GETATTR_HOP=1 -- "--for=$Q_MOD"
run f1f "$FIX/mod"   RIPWIRE_NO_BODY_FOLD=1 RIPWIRE_NO_GETATTR_HOP=1 -- "--for=$Q_MOD" --legend=full
run f2  "$FIX/mod"   RIPWIRE_NO_BODY_FOLD=1 -- "--for=$Q_MOD" --json
run x1  "$FIX/mod"   RIPWIRE_NO_BODY_FOLD=1 -- "--for=$Q_MOD"

if m="$( chk hop "$TMP/a1.xml" __getattr__ name_to_path,_LAZY_CACHE )"; then ok "A1 module __getattr__: ga=\"name_to_path,_LAZY_CACHE\" (the resolved callee first, then the body's same-file read)"; else no "A1 $m"; fi
if m="$( chk hop "$TMP/a2.xml" ConfigBox.__getattr__ DEFAULTS,given )"; then ok "A2 a class's __getattr__: ga=\"DEFAULTS,given\" (no callee; both from the body, declaration-line order)"; else no "A2 $m"; fi
if m="$( chk hop "$TMP/a3.xml" __getattr__ ALPHA,BRAVO,CHARLIE,DELTA 2 )"; then ok "A3 the cap: four names, ga_more=\"2\""; else no "A3 $m"; fi
if m="$( chk none "$TMP/b1.xml" __getattr__ )"; then ok "B1 __getattr__ is a variable, not a definition: its row carries no ga="; else no "B1 $m"; fi
if grep -q 'n="__getattr__"' "$TMP/b2.xml" && grep -q '<b ' "$TMP/b2.xml"; then
    if m="$( chk none "$TMP/b2.xml" __getattr__ )"; then ok "B2 the answer serves the __getattr__ body: no ga="; else no "B2 $m"; fi
else
    no "B2 vacuous: the fold served no body for the __getattr__ row"
fi
if m="$( chk none "$TMP/f1.xml" __getattr__ )" && m2="$( chk clause "$TMP/f1.xml" 0 )"; then ok "F1 RIPWIRE_NO_GETATTR_HOP=1: none, no clause"; else no "F1 $m ${m2:-}"; fi
if m="$( chk prefix "$TMP/a1.xml" "$TMP/f1.xml" )"; then ok "F1 prefix identity (compact)"; else no "F1 compact $m"; fi
if m="$( chk prefix "$TMP/a1f.xml" "$TMP/f1f.xml" )"; then ok "F1 prefix identity (full legend)"; else no "F1 full $m"; fi
if m="$( chk jsonnone "$TMP/f2.xml" __getattr__ ga )"; then ok "F2 --json carries no ga key (a live answer holding the row)"; else no "F2 $m"; fi
if m="$( chk clause "$TMP/a1.xml" 1 )" && m2="$( chk clause "$TMP/a1f.xml" 1 )"; then ok "L1 the clause rides in both dialects"; else no "L1 $m ${m2:-}"; fi
if m="$( chk clause "$TMP/b1.xml" 0 )"; then ok "L2 no ga=: no clause"; else no "L2 $m"; fi
if cmp -s "$TMP/a1.xml" "$TMP/x1.xml"; then ok "X1 determinism"; else no "X1 two runs differ"; fi
if command -v xmllint >/dev/null 2>&1; then
    bad=0; for f in a1 a1f a2 a3 b1 b2; do xmllint --noout "$TMP/$f.xml" 2>/dev/null || { bad=1; no "X2 $f.xml not well-formed"; }; done
    [ "$bad" = 0 ] && ok "X2 xmllint well-formed"
else
    echo "  SKIP  X2 xmllint not installed"
fi
[ "$fail" = 0 ] && echo "forgetattrhopcheck: PASS" || echo "forgetattrhopcheck: FAIL"
exit "$fail"
