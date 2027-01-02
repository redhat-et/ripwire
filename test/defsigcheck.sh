#!/usr/bin/env bash
# defsigcheck.sh — S6 SIG-ON-DEFS (src/defsigswitch.h, defslookup.h defSigLine, fortinyshape.h sigSuffix): the signature line on a
# --defs row (sig=) and on a where-defined question's tiny page (" | SIG" after the named definition's line). COMMON_RULES
# GATE-CONTRACT items 1, 2, 7, 10.
# ARMS (every arm is NEW: red on a binary without the line — it refuses --def-sigs= as an unknown flag)
#   (S0)  OFF arm: RIPWIRE_DEF_SIGS=0 and --def-sigs=off are byte-identical to each other on every fixture; ON minus sig= (and its
#         legend reading) is byte-identical to OFF; ON != OFF on the fixture set (FAIL when the switch changes nothing). FLAG OVER ENV
#         both ways. The flag is refused without --defs / --for and on a bad value.
#   (S1)  one fixture per language (C, C++, Python, TS, Rust, Go): --defs=NAME prints sig= on its row, holding the name and its first
#         parameter; the count of rows with sig= is printed per language and the arm FAILs on zero
#   (S2)  band: (ON row bytes - OFF bytes) / rows <= 100 on every fixture, the mean printed (GATE-CONTRACT 2: vs OFF at the same HEAD);
#         the legend's one sig= reading is paid once per answer and printed apart
#   (S3)  a signature longer than the cap is cut with an ellipsis (premise: the long fixture's ON row is printed and cut)
#   (S4)  tiny page: a where-defined question about a uniquely named function prints " | " + its signature on the named line, and a
#         non-where-defined question on the same fixture prints none (premise counts both sides, FAIL on zero)
#   (S5)  well formed (xmllint) on every ON answer
#   (S6)  INVARIANTS I6: a spelled --def-sigs=off|on rides the --defs page's next=; unspelled, next= carries none (premise: next= seen)
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${RIPWIRE_BIN:-${1:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN -- build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" defsigcheck   # a binary that cannot run fails every arm: stop before them
command -v python3 >/dev/null 2>&1 || { echo "defsigcheck: python3 required"; exit 2; }
command -v xmllint >/dev/null 2>&1 || { echo "defsigcheck: xmllint required"; exit 2; }
WORK="$( mktemp -d )"; trap 'rm -rf "$WORK"' EXIT
echo "defsigcheck: BIN=$BIN"
unset RIPWIRE_DEF_SIGS
fail=0
python3 -I - "$BIN" "$WORK" <<'PY' || fail=1
import os, re, subprocess, sys
BIN, WORK = sys.argv[1], sys.argv[2]
bad = [0]
def ok(m): print("  PASS  " + m)
def no(m): print("  FAIL  " + m); bad[0] = 1

def fixture(name, files):
    d = os.path.join(WORK, name)
    for p, t in files.items():
        f = os.path.join(d, p); os.makedirs(os.path.dirname(f), exist_ok=True)
        open(f, "w").write(t)
    return d

def run(repo, argv, env_off=False):
    env = {k: v for k, v in os.environ.items() if not k.startswith("RIPWIRE_")}
    env.update(HOME=os.path.join(WORK, "home"), TMPDIR=os.path.join(WORK, "tmp") + "/")
    os.makedirs(env["TMPDIR"], exist_ok=True); os.makedirs(env["HOME"], exist_ok=True)
    if env_off: env["RIPWIRE_DEF_SIGS"] = "0"
    p = subprocess.run([BIN, repo, "--no-cache"] + list(argv), cwd=repo, env=env, capture_output=True, stdin=subprocess.DEVNULL, timeout=300)
    return p.returncode, p.stdout.decode("utf8", "replace"), p.stderr.decode("utf8", "replace")

LONG = "long_signature_fn"
LANGS = {
 "C": ({"lib.c": "int sig_c_fn(int alpha, const char *beta)\n{\n    return alpha + beta[0];\n}\n"
                 "int %s(int a_parameter_one, int a_parameter_two, int a_parameter_three, int a_parameter_four, int a_parameter_five)\n{\n    return 0;\n}\n" % LONG,
        "a.c": "int sig_c_fn(int alpha, const char *beta);\nint use_a(void)\n{\n    return sig_c_fn(1, \"x\");\n}\n"}, "sig_c_fn", "alpha"),
 "C++": ({"lib.cpp": "namespace ns {\nint sigCcFn(int alpha, double beta)\n{\n    return alpha;\n}\n}\n"}, "sigCcFn", "alpha"),
 "Python": ({"pkg/__init__.py": "", "pkg/lib.py": "def sig_py_fn(alpha: int, beta: str = \"b\") -> int:\n    return alpha\n"}, "sig_py_fn", "alpha"),
 "TS": ({"src/lib.ts": "export function sigTsFn(alpha: number, beta: string): number {\n  return alpha;\n}\n"}, "sigTsFn", "alpha"),
 "Rust": ({"Cargo.toml": "[package]\nname = \"fix\"\nversion = \"0.1.0\"\n", "src/lib.rs": "pub fn sig_rs_fn(alpha: i32, beta: &str) -> i32 {\n    alpha\n}\n"}, "sig_rs_fn", "alpha"),
 "Go": ({"go.mod": "module example.com/fix\n\ngo 1.21\n", "p/p.go": "package p\n\nfunc SigGoFn(alpha int, beta string) int {\n\treturn alpha\n}\n"}, "SigGoFn", "alpha"),
}

SIG = re.compile(r' sig="[^"]*"')
# the legend's sig= reading, full and compact dialect (both carried only when a row carries sig=)
READINGS = ("sig= the signature up to the body, whitespace folded, cut past 90 B with an ellipsis. ",
            " d sig=: the signature up to the body, cut past 90 B with an ellipsis.")
def unlegend(a):
    for r in READINGS:
        a = a.replace(r, "")
    return a
def strip(a):
    return unlegend(SIG.sub("", a))

differ = 0; seen = 0; per = {}; deltas = []; legend_cost = []
for lang, (files, name, param) in LANGS.items():
    repo = fixture("l-" + lang.replace("+", "p"), files)
    rc, on, e = run(repo, ["--defs=" + name])
    _, off_env, _ = run(repo, ["--defs=" + name], env_off=True)
    _, off_arg, _ = run(repo, ["--defs=" + name, "--def-sigs=off"])
    _, over, _ = run(repo, ["--defs=" + name, "--def-sigs=on"], env_off=True)
    if rc != 0 or "<defs" not in on:
        no("(S1) %s: --defs=%s rc=%d (stderr %s)" % (lang, name, rc, e.strip()[:160])); continue
    seen += 1
    if off_env != off_arg: no("(S0) %s: RIPWIRE_DEF_SIGS=0 and --def-sigs=off differ" % lang)
    if over != on: no("(S0) %s: RIPWIRE_DEF_SIGS=0 --def-sigs=on is not the ON answer (flag over env)" % lang)
    if strip(on) != off_arg: no("(S0) %s: ON minus sig= != OFF" % lang)
    differ += on != off_arg
    rows = re.findall(r"<d [^>]*/>", on)
    sigs = [m for m in (re.search(r' sig="([^"]*)"', r) for r in rows) if m]
    good = [s for s in sigs if name in s.group(1) and param in s.group(1)]
    per[lang] = len(good)
    print("  (S1) %-6s rows %d, sig= on %d, holding name+param %d: %s" % (lang, len(rows), len(sigs), len(good), sigs[0].group(1) if sigs else "-"))
    if not good: no("(S1) %s: no sig= holding `%s` and `%s`" % (lang, name, param))
    if rows:
        # the band is the row's own bytes; the legend reading is paid once per answer and printed apart
        d = (len(unlegend(on).encode()) - len(off_arg.encode())) / len(rows); deltas.append(d)
        legend_cost.append(len(on.encode()) - len(unlegend(on).encode()))
        if d > 100: no("(S2) %s: +%.1f B per row over OFF (band 100)" % (lang, d))
    x = subprocess.run(["xmllint", "--noout", "-"], input=on.encode(), capture_output=True)
    if x.returncode != 0: no("(S5) %s: not well formed: %s" % (lang, x.stderr.decode()[:200]))
print("  (S0) fixtures answered %d, ON != OFF on %d" % (seen, differ))
if seen == 0 or differ == 0: no("(S0) premise: the switch changed nothing on the fixture set")
if sum(per.values()) == 0: no("(S1) premise: no sig= seen on any language")
elif all(per.get(l, 0) > 0 for l in LANGS): ok("(S1) sig= with the name and its first parameter in every language (%d)" % len(per))
if deltas:
    print("  (S2) row bytes over OFF: mean %.1f, max %.1f (band 100); the legend reading adds %d B once per answer" % (sum(deltas) / len(deltas), max(deltas), max(legend_cost)))
    if max(deltas) <= 100: ok("(S2) band holds on every fixture")

# (S3) the cap
crepo = os.path.join(WORK, "l-C")
_, lon, _ = run(crepo, ["--defs=" + LONG])
m = re.search(r' sig="([^"]*)"', lon)
print("  (S3) long signature: %s" % (m.group(1) if m else "none"))
if not m: no("(S3) premise: the long fixture printed no sig=")
elif not m.group(1).endswith("…") or len(m.group(1).encode()) > 90 + 3: no("(S3) a %d-byte sig= not cut with an ellipsis at 90 B" % len(m.group(1).encode()))
else: ok("(S3) a long signature is cut at the cap with an ellipsis")

# (S4) the tiny page
wd_seen = other_seen = 0
for lang, (files, name, param) in LANGS.items():
    repo = os.path.join(WORK, "l-" + lang.replace("+", "p"))
    for q, want in (("Where is `%s` defined?" % name, True), ("`%s`" % name, False)):
        # --no-verb-route: S2 (#909) answers a plain where-defined question with the defs verb; this arm is the tiny page's
        rc, a, _ = run(repo, ["--for=" + q, "--no-verb-route"])
        _, aoff, _ = run(repo, ["--for=" + q, "--no-verb-route", "--def-sigs=off"])
        if ' shape="tiny"' not in a[:600]:
            print("  note (S4) %s %r: not a tiny page — not counted" % (lang, q)); continue
        line = re.search(r"<sigs shown=[^>]*><!\[CDATA\[(.*?)\]\]>", a, re.S)
        has = bool(line) and any((" " + name + " | ") in l and param in l for l in line.group(1).split("\n"))
        if want:
            wd_seen += 1
            if not has: no("(S4) %s: where-defined tiny page has no signature on the `%s` line" % (lang, name))
            if " | " in aoff.split("<more", 1)[0] and "CDATA" in aoff:
                if re.search(r"<sigs shown=[^>]*><!\[CDATA\[[^\]]* \| ", aoff): no("(S4) %s: --def-sigs=off still prints a signature on the tiny page" % lang)
        else:
            other_seen += 1
            if line and " | " in line.group(1): no("(S4) %s: a non-where-defined tiny page carries a signature line" % lang)
        x = subprocess.run(["xmllint", "--noout", "-"], input=a.encode(), capture_output=True)
        if x.returncode != 0: no("(S5) %s %r: not well formed" % (lang, q))
print("  (S4) tiny where-defined pages %d, other tiny pages %d" % (wd_seen, other_seen))
if wd_seen == 0: no("(S4) premise: no where-defined tiny page seen")
elif not bad[0]: ok("(S4) the named definition's tiny line carries its signature on a where-defined question only")

# (S6) INVARIANTS I6: a spelled --def-sigs= rides the --defs page's next= (premise: the page is cut, next= seen)
crepo = os.path.join(WORK, "l-C")
for spelled in ("--def-sigs=off", "--def-sigs=on"):
    _, a, _ = run(crepo, ["--defs=sig_c_fn", "--limit=1", spelled])
    nx = re.findall(r'<name [^>]*next="([^"]*)"', a)
    print("  (S6) %s: name next= %s" % (spelled, nx))
    if not nx: no("(S6) premise: --defs=sig_c_fn --limit=1 printed no next= (the fixture's two rows are one group?)")
    elif not all(spelled in n for n in nx): no("(S6) %s does not ride the --defs next=: %s" % (spelled, nx))
    else: ok("(S6) %s rides the --defs page's next=" % spelled)
_, a, _ = run(crepo, ["--defs=sig_c_fn", "--limit=1"])
nx = re.findall(r'<name [^>]*next="([^"]*)"', a)
(no if any("--def-sigs" in n for n in nx) else ok)("(S6) unspelled: the --defs next= carries no --def-sigs (the environment decides): %s" % nx)

# refusals (house shape: exit 1, empty stdout, one stderr sentence)
repo = os.path.join(WORK, "l-C")
for argv, what in ((["--defs=sig_c_fn", "--def-sigs=maybe"], "a bad value"), (["--def-sigs=off"], "no --defs / --for"), (["--callers=sig_c_fn", "--def-sigs=off"], "--callers")):
    rc, out, err = run(repo, argv)
    (ok if rc == 1 and not out and "def-sigs" in err else no)("(S0) --def-sigs refused on %s (rc=%d)" % (what, rc))
sys.exit(bad[0])
PY
[ "$fail" = 0 ] && echo "defsigcheck: PASS" || echo "defsigcheck: FAIL"
exit $fail
