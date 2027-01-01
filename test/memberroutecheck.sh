#!/usr/bin/env bash
# memberroutecheck.sh — RULE M (#933; src/forroute.h's header, src/questionsubject.h boundMember, src/verbs_forroute.h
# memberNeedsImpact): a bare --for question that names a type and its member in two backtick spans ("the `Router` interface's
# `match` method") is routed on `Router.match`, not on every `match` of the tree.
# ARMS (each counts what it saw and FAILS on zero, so a gate that routes nothing cannot pass)
#   (P)  PAIR: every spelling of the pair routes on the member. An interface method goes to --impact (its implementors are the
#        answer), a class's own method to --uses, a class's own method --uses counts nowhere to --impact; who-calls and transitive
#        questions keep their verb
#   (A)  ANSWER: the issue's question defines the member at router.ts:1, a.ts:2 and b.ts:2, names the caller at b.ts:4 and does not
#        hold Other.match (b.ts:3); its premise is that --uses=match does list b.ts:3 and that --uses=Router.match counts 0 (else the
#        arm proves nothing). Its key bodies are what a call of Router.match runs, a.ts:2 and b.ts:2, and those of Store's size are
#        store.ts:1 alone; no body of a namesake (Other.match, Shelf.size) is anywhere on either answer, and the premise is that
#        --qsubject=report, which keys the bare spans, serves it
#   (C)  CONTROL: one span, two spans in any other words, a first name that is no indexed type, a member the type does not have, two
#        different pairs, an excluded type or member and a where-used question route on the one span they routed on before the rule
#   (K)  KILL SWITCH: --qsubject=report routes every pair question on rule E's span
#   (V)  OPT-OUT: --no-verb-route prints no <route> and is the --page-bytes=12000 page (a spelled page never routes) byte for byte
#   (T)  CONTINUATION: --offset=1 on a pair question reads the next rows of the same verb
#   (B)  with BASE_BIN (a binary from before the rule) set: every control answer and every --no-verb-route page is BASE_BIN's byte
#        for byte, and every pair answer differs from it (SKIP unset)
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${RIPWIRE_BIN:-${1:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN -- build first (cmake --build build -j)"; exit 2; }
command -v python3 >/dev/null 2>&1 || { echo "memberroutecheck: python3 required"; exit 2; }
WORK="$( mktemp -d )"; trap 'rm -rf "$WORK"' EXIT
echo "memberroutecheck: BIN=$BIN BASE_BIN=${BASE_BIN:-unset}"
unset RIPWIRE_QSUBJECT
FX="$WORK/fx"; mkdir -p "$FX"
printf 'export interface Router { match(method: string, path: string): string[] }\n' >"$FX/router.ts"
printf "import { Router } from './router'\nexport class A implements Router { match(m: string, p: string) { return [m + p] } }\n" >"$FX/a.ts"
printf "import { Router } from './router'\nexport class B implements Router { match(m: string, p: string) { return [p] } }\nexport class Other { match(x: number) { return x } }\nexport function use(r: Router) { return r.match('GET', '/') }\n" >"$FX/b.ts"
printf 'export class Store { size() { return 1 } }\nexport class Shelf { size() { return 2 } }\nexport function fill(s: Store) { return s.size() }\nexport class Idle { tick() { return 0 } }\n' >"$FX/store.ts"
# arm <TAB> question <TAB> expected route kind <TAB> expected verb= <TAB> expected verb= under --qsubject=report ("-" = not compared)
cat >"$WORK/cases.tsv" <<'EOF'
P	What breaks if I change the signature of the `Router` interface's `match` method?	transitive	--impact=Router.match	--uses=match
P	What breaks if I change `Router`'s `match`?	transitive	--impact=Router.match	--uses=match
P	What breaks if I change `Router`’s `match`?	transitive	--impact=Router.match	--uses=match
P	What breaks if I change the `Router` interface's method `match`?	transitive	--impact=Router.match	--uses=match
P	What breaks if I change the `match` method of `Router`?	transitive	--impact=Router.match	--uses=Router
P	What breaks if I change `match` of the `Router` interface?	transitive	--impact=Router.match	--uses=Router
P	Who calls the `match` method of `Router`?	who-calls	--callers=Router.match	--callers=Router
P	Trace the transitive callers of `Router`'s `match`.	transitive	--impact=Router.match	--impact=match
P	What breaks if I change the `Store` class's `size` method?	direct-radius	--uses=Store.size	--uses=size
P	What breaks if I change `Idle`'s `tick`?	transitive	--impact=Idle.tick	--uses=tick
C	What breaks if I change `match`?	direct-radius	--uses=match	-
C	What breaks if I change `Router.match`?	direct-radius	--uses=Router.match	-
C	What breaks if I copy `Router` into `match`?	direct-radius	--uses=match	-
C	What breaks if I change `use`'s `match`?	direct-radius	--uses=match	-
C	What breaks if I change `Ghost`'s `match`?	direct-radius	--uses=match	-
C	What breaks if I change `Router`'s `size`?	direct-radius	--uses=size	-
C	What breaks if `Router`'s `match` returns what `Store`'s `size` returns?	direct-radius	--uses=size	-
C	What breaks if I change `fill`, not `Store`'s `size`?	direct-radius	--uses=size	-
C	What breaks if I change `Router` rather than the `match` method of `Router`?	direct-radius	--uses=Router	-
C	Where is the `match` method of `Router` used?	where-used	--uses=Router	-
EOF
rw(){ ( cd "$FX" && "$BIN" "$FX" --no-cache "$@" 2>/dev/null ); }
bs(){ ( cd "$FX" && "$BASE_BIN" "$FX" --no-cache "$@" 2>/dev/null ); }
n=0
while IFS=$'\t' read -r _ q _; do
    n=$(( n + 1 ))
    rw "--for=$q" >"$WORK/on.$n.xml" || echo "$n on rc=$?" >>"$WORK/rc.bad"
    rw "--for=$q" --qsubject=report >"$WORK/rep.$n.xml" || echo "$n report rc=$?" >>"$WORK/rc.bad"
    rw "--for=$q" --no-verb-route >"$WORK/plain.$n.xml" || echo "$n plain rc=$?" >>"$WORK/rc.bad"
    rw "--for=$q" --page-bytes=12000 >"$WORK/paged.$n.xml" || echo "$n paged rc=$?" >>"$WORK/rc.bad"
    rw "--for=$q" --offset=1 >"$WORK/next.$n.xml" || echo "$n next rc=$?" >>"$WORK/rc.bad"
    if [ -n "${BASE_BIN:-}" ]; then
        bs "--for=$q" >"$WORK/base.$n.xml" || echo "$n base rc=$?" >>"$WORK/rc.bad"
        bs "--for=$q" --no-verb-route >"$WORK/baseplain.$n.xml" || echo "$n baseplain rc=$?" >>"$WORK/rc.bad"
    fi
done <"$WORK/cases.tsv"
rw --uses=match >"$WORK/usesbare.xml" || echo "uses=match rc=$?" >>"$WORK/rc.bad"
rw --uses=Router.match >"$WORK/usesmember.xml" || echo "uses=Router.match rc=$?" >>"$WORK/rc.bad"
python3 - "$WORK" "${BASE_BIN:-}" <<'PY'
import sys, re, os
work, base = sys.argv[1], sys.argv[2]
def rd(p): return open(os.path.join(work, p), encoding="utf-8", errors="replace").read()
def route(doc):
    m = re.search(r"<route [^>]*>", re.sub(r"<!--.*?-->", "", doc, flags=re.S)); return m.group(0) if m else ""
def attr(tag, name):
    m = re.search(r" " + name + r'="([^"]*)"', tag); return m.group(1) if m else None
def body(doc): return re.sub(r"<!--.*?-->", "", doc, flags=re.S)
fails = ["exit status: " + l for l in rd("rc.bad").splitlines()] if os.path.exists(os.path.join(work, "rc.bad")) else []
seen = dict(P=0, A=0, C=0, K=0, V=0, T=0, B=0)
cases = [l.rstrip("\n").split("\t") for l in open(os.path.join(work, "cases.tsv"), encoding="utf-8")]
for n, (arm, q, kind, verb, reported) in enumerate(cases, 1):
    on, r = rd(f"on.{n}.xml"), route(rd(f"on.{n}.xml"))
    if (attr(r, "kind"), attr(r, "verb")) == (kind, verb): seen[arm] += 1
    else: fails.append(f"{arm} {q}: kind={attr(r, 'kind')} verb={attr(r, 'verb')}, want {kind} {verb}")
    if arm == "P":
        got = attr(route(rd(f"rep.{n}.xml")), "verb")
        if got == reported: seen["K"] += 1
        else: fails.append(f"K {q}: --qsubject=report routes to {got}, want {reported}")
        got = attr(route(rd(f"next.{n}.xml")), "verb")
        if got == verb + " --offset=1": seen["T"] += 1
        else: fails.append(f"T {q}: --offset=1 routes to {got}, want {verb} --offset=1")
    plain = rd(f"plain.{n}.xml")
    if plain and "<route " not in plain and plain == rd(f"paged.{n}.xml"): seen["V"] += 1
    else: fails.append(f"V {q}: --no-verb-route is not the plain --for page")
    if base:
        same = on == rd(f"base.{n}.xml")
        if same == (arm == "C") and plain == rd(f"baseplain.{n}.xml"): seen["B"] += 1
        else: fails.append(f"B {q}: " + ("a control answer or its plain page differs from BASE_BIN" if arm == "C" else "a pair answer is BASE_BIN's, or its plain page is not"))
def bodies(doc):   # every served body, as file:line of its definition
    return [attr(b, "p") + ":" + attr(b, "l") for b in re.findall(r"<b [^>]*>", body(doc))]
def keyed(doc):    # the bodies of the key group alone
    m = re.search(r'<bodies of="key".*?</bodies>', body(doc), flags=re.S); return bodies(m.group(0)) if m else []
SIZE = next(n for n, c in enumerate(cases, 1) if c[3] == "--uses=Store.size")
for n, want, namesake in ((1, ["a.ts:2", "b.ts:2"], "b.ts:3"), (SIZE, ["store.ts:1"], "store.ts:2")):
    on, rep = rd(f"on.{n}.xml"), rd(f"rep.{n}.xml")
    if sorted(keyed(on)) == want: seen["A"] += 1
    else: fails.append(f"A key bodies of question {n} are {keyed(on)}, want {want}")
    if namesake in bodies(on): fails.append(f"A question {n} serves the body of a namesake at {namesake}")
    if namesake not in keyed(rep): fails.append(f"A premise: --qsubject=report does not key the namesake at {namesake}")
answer, bare = body(rd("on.1.xml")), body(rd("usesbare.xml"))
OTHER = 'p="b.ts:3"'   # Other.match
for at in ("router.ts:1", "a.ts:2", "b.ts:2", "b.ts:4"):
    if f'p="{at}"' in answer: seen["A"] += 1
    else: fails.append(f"A the issue's question does not list {at}")
if OTHER in answer: fails.append("A the issue's question lists Other.match")
if OTHER not in bare: fails.append("A premise: --uses=match does not list Other.match")
if ' count="0"' not in body(rd("usesmember.xml")): fails.append("A premise: --uses=Router.match counts a use")
print(f"  (B) {'SKIP (BASE_BIN unset)' if not base else str(seen['B']) + ' answers vs BASE_BIN'}")
print("  counts: " + " ".join(f"{k}={v}" for k, v in seen.items()))
for k in "PACKVT":
    if seen[k] == 0: fails.append(f"premise: arm {k} saw 0 cases")
for f in fails: print("FAIL " + f)
print("memberroutecheck: " + ("FAIL" if fails else "PASS") + f" ({len(cases)} questions, {len(fails)} failures)")
sys.exit(1 if fails else 0)
PY
