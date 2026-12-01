#!/usr/bin/env bash
# orientskeletoncheck.sh — ORIENT-SKELETON (card 12-01; src/forskeleton.h, the switch src/forskeletonswitch.h, the call site
# runForSkeleton in src/verbs_for.h): page 1 of a --for answer to a SUBJECT-LESS WHOLE-REPO ORIENT question is the repo's directory
# skeleton (<ctx shape="skeleton">) instead of the ranked rows. DEFAULT ON; OFF = RIPWIRE_SKELETON=0 or --skeleton=off (the flag
# decides over the env, both ways).
# ARMS (each counts what it saw and FAILS on zero — COMMON_RULES GATE-CONTRACT items 1 and 7)
#   (T)  TRIGGER: every whole-repo orient question below is served the skeleton — counted
#   (N)  NEVER: topic orient, how-it-works, lookup and change questions (the L4 rows' own wording among them) are never served it,
#        and each one's answer is the RIPWIRE_SKELETON=0 answer byte for byte — counted
#   (S)  SHAPE: a skeleton page is well-formed XML, at most 7,000 B, prints every row (shown= = dirs=), lists no test, doc, example or
#        tool file, names the program entry (main.c:main), splits the directory holding most of the code into ~{lead,lead}
#        call-graph clusters named by lead-file stems, and on that tree has >= 5 rows with none holding > 40 % of prod_files=
#   (L)  RANKED TAIL (SKELETON-RANKED-TAIL): after the rows, a <ranked> block of name@path:line rows — counted — with
#        ranked_shown= = its row count <= ranked_total=; production paths only; no name the page's in= or entry: prints, no row
#        twice; the entries' reach first (every row main reaches within two calls before any other), each part most-called first
#        (callers from --graph-query fanin(all,N), non-increasing — counted pairs); a spelled --page-bytes / --token-budget
#        between the rows alone and the full page keeps the skeleton and shrinks the tail to a prefix within that ceiling
#   (O)  OFF: --skeleton=off and RIPWIRE_SKELETON=0 serve no skeleton and the same answer (the spelled flag rides its next=, I6,
#        which est_tokens= prices: both aside); ON != OFF (the OFF-arm premise)
#   (F)  FLAG OVER ENV: RIPWIRE_SKELETON=0 --skeleton=on serves it; RIPWIRE_SKELETON=1 --skeleton=off does not
#   (X)  NEXT: the skeleton's next= is the same question with --skeleton=off, and running it serves the OFF answer byte for byte
#   (M)  CEILINGS: a --token-budget / --page-bytes the skeleton fits (100000 tokens; 0 = whole; 12000 B) serves the default skeleton
#        but for the spelled flag on next= (and est_tokens=, which prices it); one it does not fit (50 tokens; 1500 B) serves the
#        ranked answer, as RIPWIRE_SKELETON=0 does, byte for byte — counted
#   (P)  PAGES + FORMS: --page-bytes=12000:2, --json and --signatures-only serve no skeleton
#   (R)  REFUSED: --skeleton=maybe and --skeleton=on without --for exit non-zero
#   (B)  with BASE_BIN (a binary from before the skeleton existed) set: every OFF answer equals BASE_BIN's byte for byte (SKIP unset)
#   (D)  deterministic: two default runs are byte-identical
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${RIPWIRE_BIN:-${1:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN -- build first (cmake --build build -j)"; exit 2; }
command -v python3 >/dev/null 2>&1 || { echo "orientskeletoncheck: python3 required"; exit 2; }
WORK="$( mktemp -d )"; trap 'rm -rf "$WORK"' EXIT
echo "orientskeletoncheck: BIN=$BIN BASE_BIN=${BASE_BIN:-unset}"
unset RIPWIRE_SKELETON
FX="$WORK/fx"
python3 - "$FX" <<'PY'
import os, sys
fx = sys.argv[1]
def put(rel, text):
    p = os.path.join(fx, rel); os.makedirs(os.path.dirname(p), exist_ok=True); open(p, "w").write(text)
put("main.c", "int app_run( int argc );\nint main( int argc, char** argv ) { (void)argv; return app_run( argc ); }\n")
mods = {"src/core": ["engine", "state", "config", "events", "timer", "log"], "src/ui": ["window", "pane", "layout", "draw", "input"],
        "src/net": ["socket", "proto", "server", "client"], "lib": ["strbuf", "list", "hash"]}
for d, names in mods.items():
    for k, n in enumerate(names):
        callee = names[k + 1] if k + 1 < len(names) else "strbuf"
        put(f"{d}/{n}.c", f"int {callee}_init( int x );\nint log_write( int x );\nint {n}_init( int x ) {{ return {callee}_init( x ) + log_write( x ); }}\n")
put("src/core/engine.c", "int state_init( int x );\nint window_init( int x );\nint socket_init( int x );\n"
    "int app_run( int x ) { return state_init( x ) + window_init( x ) + socket_init( x ); }\nint engine_init( int x ) { return x; }\n")
put("src/core/log.c", "int log_write( int x ) { return x; }\nint log_init( int x ) { return x; }\n")
put("lib/hash.c", "int hash_init( int x ) { return x; }\n")
for side in ("alpha", "beta"):   # the directory that holds most of the code: two call clusters around their hubs
    put(f"big/{side}_hub.c", f"int {side}_hub( int x ) {{ return x; }}\n")
    for k in range(22):
        put(f"big/{side}_{k:02d}.c", f"int {side}_hub( int x );\nint {side}_{k:02d}_step( int x ) {{ return {side}_hub( x ) + {side}_hub( x + 1 ); }}\n")
put("tests/test_core.c", "int engine_init( int x );\nint test_engine( void ) { return engine_init( 1 ); }\n")
put("docs/GUIDE.md", "# Guide\n\nHow the engine works.\n")
put("examples/demo.c", "int app_run( int x );\nint demo( void ) { return app_run( 0 ); }\n")
put("tools/gen.py", "def generate(path):\n    return path\n")
PY
cat >"$WORK/pos.txt" <<'EOF'
map of codebase: main subsystems, key files, entry points
main subsystems key files entry points
main subsystems, key files, entry points - codebase map
give me an overview of this repo
what is the architecture of this project?
Give me a map of the codebase: its subsystems and key files
EOF
cat >"$WORK/neg.txt" <<'EOF'
add a new built-in widget, base Widget class, widget exports
copy mode entering, copy mode files and functions
how does routing work: router selection, path matching, handler dispatch
how does the engine start the window and the socket
where is app_run defined
who calls `log_write`
overview of the networking subsystem
architecture of the ui layer
map of `engine_init` callers
explain how events flow through the engine
which files implement the window layout
rename strbuf_init to strbuf_create
what does the hub of big do
EOF
rw(){ ( cd "$FX" && "$BIN" "$FX" --no-cache "--for=$1" "${@:2}" 2>/dev/null ); }
n=0
while IFS= read -r q; do
    n=$(( n + 1 ))
    rw "$q" >"$WORK/pos.$n.on"   # status: output only — the python judge below reads every file and fails on what it holds
    rw "$q" --skeleton=off >"$WORK/pos.$n.offflag"   # status: output only — the python judge below reads every file and fails on what it holds
    RIPWIRE_SKELETON=0 rw "$q" >"$WORK/pos.$n.offenv"   # status: output only — the python judge below reads every file and fails on what it holds
    if [ -n "${BASE_BIN:-}" ]; then ( cd "$FX" && "$BASE_BIN" "$FX" --no-cache "--for=$q" 2>/dev/null ) >"$WORK/pos.$n.base"; fi   # status: output only — the python judge below reads every file and fails on what it holds
done <"$WORK/pos.txt"
n=0
while IFS= read -r q; do
    n=$(( n + 1 ))
    rw "$q" >"$WORK/neg.$n.on"   # status: output only — the python judge below reads every file and fails on what it holds
    RIPWIRE_SKELETON=0 rw "$q" >"$WORK/neg.$n.offenv"   # status: output only — the python judge below reads every file and fails on what it holds
    if [ -n "${BASE_BIN:-}" ]; then ( cd "$FX" && "$BASE_BIN" "$FX" --no-cache "--for=$q" 2>/dev/null ) >"$WORK/neg.$n.base"; fi   # status: output only — the python judge below reads every file and fails on what it holds
done <"$WORK/neg.txt"
Q1="$( head -1 "$WORK/pos.txt" )"
rw "$Q1" >"$WORK/det.on"   # status: output only — the python judge below reads every file and fails on what it holds
RIPWIRE_SKELETON=0 rw "$Q1" --skeleton=on >"$WORK/flag.on"   # status: output only — the python judge below reads every file and fails on what it holds
RIPWIRE_SKELETON=1 rw "$Q1" --skeleton=off >"$WORK/flag.off"   # status: output only — the python judge below reads every file and fails on what it holds
for spec in "--token-budget=100000" "--page-bytes=0" "--page-bytes=12000" "--token-budget=50" "--page-bytes=1500"; do
    tag="$( printf '%s' "$spec" | tr -c 'a-z0-9' '_' )"
    rw "$Q1" "$spec" >"$WORK/ceil.$tag.on"   # status: output only — the python judge below reads every file and fails on what it holds
    RIPWIRE_SKELETON=0 rw "$Q1" "$spec" >"$WORK/ceil.$tag.off"   # status: output only — the python judge below reads every file and fails on what it holds
done
rw "$Q1" --page-bytes=12000:2 >"$WORK/form.page2"   # status: output only — the python judge below reads every file and fails on what it holds
rw "$Q1" --json >"$WORK/form.json"   # status: output only — the python judge below reads every file and fails on what it holds
rw "$Q1" --signatures-only >"$WORK/form.sigs"   # status: output only — the python judge below reads every file and fails on what it holds
rc_bad=0; rw "$Q1" --skeleton=maybe >/dev/null || rc_bad=$?
rc_nofor=0; ( cd "$FX" && "$BIN" "$FX" --no-cache --skeleton=on >/dev/null 2>&1 ) || rc_nofor=$?
python3 - "$WORK" "$BIN" "$FX" "${BASE_BIN:-}" "$rc_bad" "$rc_nofor" <<'PY'
import sys, os, re, shlex, subprocess, html
import xml.etree.ElementTree as ET
work, binp, fx, base, rc_bad, rc_nofor = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4], int(sys.argv[5]), int(sys.argv[6])
def rd(p): return open(os.path.join(work, p), encoding="utf-8", errors="replace").read()
def isskel(doc): return doc.startswith("<ctx") and ' shape="skeleton"' in doc[:doc.find(">") + 1]
def norm(doc):
    # a spelled --skeleton=off rides the answer's next= (I6), and est_tokens= prices those bytes: the flag and the price aside
    return re.sub(r' est_tokens="\d+"', "", doc.replace(" --skeleton=off", ""))
def attr(doc, name):
    m = re.search(r' ' + name + r'="([^"]*)"', doc[:doc.find(">") + 1]); return html.unescape(m.group(1)) if m else None
fails = []
seen = dict(T=0, N=0, S=0, L=0, Lent=0, Lord=0, Lcut=0, O=0, Odiff=0, F=0, X=0, M=0, Mout=0, P=0, B=0, D=0, R=0)
pos = [l.rstrip("\n") for l in open(os.path.join(work, "pos.txt"))]
neg = [l.rstrip("\n") for l in open(os.path.join(work, "neg.txt"))]
for n, q in enumerate(pos, 1):
    on, off, offenv = rd(f"pos.{n}.on"), rd(f"pos.{n}.offflag"), rd(f"pos.{n}.offenv")
    seen["T"] += 1
    print(f"  (T) {'ok  ' if isskel(on) else 'FAIL'} skeleton served ({len(on)} B): {q}")
    if not isskel(on): fails.append(f"T {q!r}: no skeleton")
    seen["O"] += 1
    if isskel(off) or isskel(offenv) or norm(off) != norm(offenv) or not off.startswith("<ctx"): fails.append(f"O {q!r}: OFF arms differ or serve the skeleton")
    seen["Odiff"] += on != off
    if base:
        seen["B"] += 1
        if rd(f"pos.{n}.base") != off: fails.append(f"B {q!r}: OFF is not BASE_BIN's answer")
for n, q in enumerate(neg, 1):
    on, off = rd(f"neg.{n}.on"), rd(f"neg.{n}.offenv")
    seen["N"] += 1
    ok = not isskel(on) and on == off and len(on) > 0   # a routed answer (who calls) opens with its legend comment, not <ctx
    print(f"  (N) {'ok  ' if ok else 'FAIL'} ranked answer, byte-identical to OFF: {q}")
    if not ok: fails.append(f"N {q!r}: skeleton served, or ON != OFF")
    if base:
        seen["B"] += 1
        if rd(f"neg.{n}.base") != on: fails.append(f"B {q!r}: the answer is not BASE_BIN's")
# (S) the shape, on the first positive
doc = rd("pos.1.on")
if isskel(doc):
    seen["S"] += 1
    try: ET.fromstring(doc)
    except ET.ParseError as e: fails.append(f"S not well-formed: {e}")
    if "--" in "".join(re.findall(r"<!--(.*?)-->", doc, re.S)): fails.append("S a double hyphen inside the legend comment")
    if len(doc.encode()) > 7000: fails.append(f"S page is {len(doc.encode())} B, over 7,000")
    body = doc[doc.find("<![CDATA[") + 9:doc.find("]]>")]
    lines = [l for l in body.split("\n") if l]
    rows = [l for l in lines if not l.startswith("entry:")]
    entry = [l for l in lines if l.startswith("entry:")]
    print(f"  (S) {len(rows)} rows, {len(doc.encode())} B; entry line {entry[0] if entry else None!r}")
    for r in rows: print("      " + r[:150])
    if attr(doc, "shown") != attr(doc, "dirs") or str(len(rows)) != attr(doc, "dirs"): fails.append(f"S shown={attr(doc, 'shown')} dirs={attr(doc, 'dirs')} rows={len(rows)}")
    if not entry or "main.c:main" not in entry[0]: fails.append("S the entry line does not name main.c:main")
    for bad in ("test_core.c", "GUIDE.md", "demo.c", "gen.py"):
        if bad in body: fails.append(f"S a non-production file is listed: {bad}")
    prod = int(attr(doc, "prod_files") or 0)
    counts = [int(m.group(1)) for r in rows for m in [re.match(r"^.*?/ \((\d+)\)", r)] if m]
    clusters = [r for r in rows if re.match(r"^big ~\{(alpha|beta)_hub,", r)]
    if prod == 0 or len(counts) != len(rows): fails.append(f"S prod_files={prod}, counted rows {len(counts)} of {len(rows)}")
    if len(rows) < 5 or (counts and max(counts) * 100 > 40 * prod): fails.append(f"S flat-tree rule: {len(rows)} rows, largest {max(counts or [0])} of {prod}")
    if len(clusters) != 2: fails.append(f"S big/ is not split into its two hub clusters named by lead-file stems: {clusters}")
    if not re.search(r"\| in= \S+@\S+:\d+", body): fails.append("S no in= name@file:line symbol")
else:
    fails.append("S no skeleton page to check")
# (L) the ranked tail
def ranked_rows(d):
    m = re.search(r"<ranked><!\[CDATA\[\n(.*?)\]\]></ranked>", d, re.S)
    return [l for l in m.group(1).split("\n") if l] if m else []
if isskel(doc):
    rows_l = ranked_rows(doc)
    seen["L"] += len(rows_l)
    print(f"  (L) {len(rows_l)} ranked rows, ranked_shown={attr(doc, 'ranked_shown')} ranked_total={attr(doc, 'ranked_total')}")
    for r in rows_l[:12]: print("      " + r)
    if attr(doc, "ranked_shown") != str(len(rows_l)) or int(attr(doc, "ranked_total") or 0) < len(rows_l): fails.append("L ranked_shown= / ranked_total= do not match the block")
    parsed = [re.fullmatch(r"(.+)@([^@:]+):(\d+)", r) for r in rows_l]
    if not all(parsed): fails.append(f"L a row is not name@path:line: {[r for r, p in zip(rows_l, parsed) if not p][:3]}")
    names = [p.group(1) for p in parsed if p]
    paths = [p.group(2) for p in parsed if p]
    if any(re.match(r"(tests|docs|examples|tools)/", x) for x in paths): fails.append(f"L a non-production path: {paths}")
    body0 = doc[doc.find("<![CDATA[") + 9:doc.find("]]>")]
    printed = set(re.findall(r"(\S+)@\S+:\d+", body0.split("\n", 1)[1] if "\n" in body0 else "")) | {e.rsplit(":", 1)[1] for e in re.findall(r"\S+:\w+", body0.split("\n", 1)[0])}
    if set(names) & printed: fails.append(f"L rows the skeleton already names: {sorted(set(names) & printed)}")
    if len(set(rows_l)) != len(rows_l): fails.append("L a row printed twice")
    def gq(expr):
        out = subprocess.run([binp, fx, "--no-cache", "--graph-query=" + expr, "--top-k=3000"], cwd=fx, capture_output=True).stdout.decode()
        return {f"{n}@{p}" for n, p in re.findall(r'<s t="[^"]*" n="([^"]*)" p="([^"]*)"', out)}
    callers = {}
    for k in range(1, 40):
        got = gq(f"fanin(all,{k})")
        if not got: break
        for r in got: callers[r] = k
    entry_reach = gq('callees(name("main"),2)')
    in_entry = [r in entry_reach for r in rows_l]
    if True in in_entry and False in in_entry and in_entry.index(False) < len(in_entry) - 1 - in_entry[::-1].index(True): fails.append("L an entry-reach row follows a lead-file row")
    seen["Lent"] = sum(in_entry)
    pairs = 0
    for a, b, ea, eb in zip(rows_l, rows_l[1:], in_entry, in_entry[1:]):
        if ea != eb: continue
        pairs += 1
        if callers.get(a, 0) < callers.get(b, 0): fails.append(f"L not most-called first: {a} ({callers.get(a, 0)}) before {b} ({callers.get(b, 0)})")
    seen["Lord"] = pairs
    # a ceiling between the rows alone and the full page: the skeleton stays, its tail a shorter prefix within the ceiling
    for spec in (f"--page-bytes={len(doc.encode()) - 60}", f"--token-budget={int(attr(doc, 'est_tokens')) - 15}"):
        cut = subprocess.run([binp, fx, "--no-cache", "--for=" + pos[0], spec], cwd=fx, capture_output=True,
                             env={k: v for k, v in os.environ.items() if k != "RIPWIRE_SKELETON"}).stdout.decode("utf-8", "replace")
        rc_ = ranked_rows(cut)
        ok = isskel(cut) and 0 < len(rc_) < len(rows_l) and rows_l[:len(rc_)] == rc_ and attr(cut, "ranked_total") == attr(doc, "ranked_total") \
            and (len(cut.encode()) <= int(spec.split("=")[1]) if "page-bytes" in spec else int(attr(cut, "est_tokens")) <= int(spec.split("=")[1]))
        seen["Lcut"] += 1
        print(f"  (L) {'ok  ' if ok else 'FAIL'} {spec}: skeleton kept, tail {len(rc_)} of {len(rows_l)} rows, {len(cut.encode())} B")
        if not ok: fails.append(f"L {spec}: not the skeleton with a shorter tail prefix within the ceiling")
else:
    fails.append("L no skeleton page to check")
# (F) flag over env
seen["F"] += 2
if not isskel(rd("flag.on")): fails.append("F RIPWIRE_SKELETON=0 --skeleton=on serves no skeleton")
if isskel(rd("flag.off")): fails.append("F RIPWIRE_SKELETON=1 --skeleton=off serves the skeleton")
# (X) next= is the OFF answer
if isskel(doc):
    nxt = attr(doc, "next") or ""
    seen["X"] += 1
    argv = shlex.split(nxt)
    if "--skeleton=off" not in argv: fails.append(f"X next= does not carry --skeleton=off: {nxt!r}")
    got = subprocess.run([binp, fx, "--no-cache"] + argv, cwd=fx, capture_output=True, env={k: v for k, v in os.environ.items() if k != "RIPWIRE_SKELETON"}).stdout.decode("utf-8", "replace")
    if got != rd("pos.1.offflag"): fails.append("X running next= is not the --skeleton=off answer")
# (M) ceilings
for spec, fits in (("--token-budget=100000", True), ("--page-bytes=0", True), ("--page-bytes=12000", True), ("--token-budget=50", False), ("--page-bytes=1500", False)):
    tag = re.sub(r"[^a-z0-9]", "_", spec)
    on, off = rd(f"ceil.{tag}.on"), rd(f"ceil.{tag}.off")
    seen["M"] += 1
    if fits:
        same = isskel(on) and norm(on.replace(" " + spec, "", 1)) == norm(doc)
        print(f"  (M) {'ok  ' if same else 'FAIL'} {spec}: the default skeleton, the flag on next= aside")
        if not same: fails.append(f"M {spec}: not the default skeleton")
    else:
        seen["Mout"] += 1
        ok = not isskel(on) and on == off
        print(f"  (M) {'ok  ' if ok else 'FAIL'} {spec}: over the ceiling, the ranked answer as OFF serves it")
        if not ok: fails.append(f"M {spec}: skeleton served over its ceiling, or not the OFF answer")
# (P) other pages and forms
for f in ("form.page2", "form.json", "form.sigs"):
    seen["P"] += 1
    if isskel(rd(f)) or "shape=\"skeleton\"" in rd(f): fails.append(f"P {f}: skeleton served")
# (R) refusals
seen["R"] += 2
if rc_bad == 0: fails.append("R --skeleton=maybe was accepted")
if rc_nofor == 0: fails.append("R --skeleton=on without --for was accepted")
# (D) deterministic
seen["D"] += 1
if rd("det.on") != doc: fails.append("D two default runs differ")
print("  counts:", seen)
for k in ("T", "N", "S", "L", "Lent", "Lord", "Lcut", "O", "Odiff", "F", "X", "M", "Mout", "P", "R", "D"):
    if seen[k] == 0: fails.append(f"premise: arm {k} saw nothing")
if not base: print("  (B) SKIP: BASE_BIN unset")
for f in fails: print("FAIL", f)
print("orientskeletoncheck:", "FAIL" if fails else "PASS", f"({len(fails)} failures)")
sys.exit(1 if fails else 0)
PY
