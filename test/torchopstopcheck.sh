#!/usr/bin/env bash
# torchopstopcheck.sh — FALSE-STOP-TORCHOP (src/valuerefs.h firstTorchOpRegistered, src/verbs_navigate.h impactTorchOpNext,
# src/lookupstop.h impactClause): an --impact answer whose reach holds a C/C++ function a PyTorch op registration names
# (ops.def / ops.impl / m.impl inside a TORCH_LIBRARY* block, or TORCH_BOX(&fn)) never says "covered:". Python calls that
# function through torch.ops.<ns>.<op>, an edge the indexed call graph does not hold, so the whole-reach claim would be a false
# terminal stop (WRONG-STOP = 0). The root's next= is a literal search for the registered name instead (--grep=NAME).
# Fixture: test/torchopfix (a TORCH_LIBRARY_EXPAND ops.impl, a STABLE_TORCH_LIBRARY_IMPL TORCH_BOX, an ordinary C++ chain, and a
# function handed to a non-torch .impl() outside any TORCH_LIBRARY block). COMMON_RULES GATE-CONTRACT items 1, 2, 7, 10.
# ARMS
#   (T1)  POSITIVE: --impact=my_norm_kernel (ops.impl inside TORCH_LIBRARY_EXPAND) and --impact=my_add_kernel (TORCH_BOX inside
#         STABLE_TORCH_LIBRARY_IMPL), both legend postures: no stop=, no "covered:", root next="--grep=<registered caller>", and
#         the reach rows unchanged (reaches="1"). RED on a binary without the fix: it prints stop="covered: …".
#   (T2)  --callers on the kernels never prints "covered:" (a 1-hop answer: its own exact clause, or none).
#   (T3)  CONTROLS: --impact=plain_kernel (an ordinary C++ chain) and --impact=lone_kernel (a non-torch r.impl() outside any
#         TORCH_LIBRARY block) keep stop="covered: …" and next="--safe-delete=…". With RIPWIRE_BASE_BIN set, byte-identical to it.
#   (T4)  OFF: --exploratory-stop=off on the positive set keeps next="--safe-delete=…" and no stop= (the change rides the switch).
#         With RIPWIRE_BASE_BIN set, byte-identical to the base binary's OFF answer.
#   Premise: every arm counts the answers it judged and FAILs on zero.
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${RIPWIRE_BIN:-${1:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN -- build first (cmake --build build -j)"; exit 2; }
command -v python3 >/dev/null 2>&1 || { echo "torchopstopcheck: python3 required"; exit 2; }
BASE="${RIPWIRE_BASE_BIN:-}"
FIX="$ROOT/test/torchopfix"
[ -d "$FIX" ] || { echo "torchopstopcheck: missing fixture $FIX"; exit 2; }
WORK="$( mktemp -d )"; trap 'rm -rf "$WORK"' EXIT
echo "torchopstopcheck: BIN=$BIN${BASE:+ BASE=$BASE}"
unset RIPWIRE_EXPLORATORY_STOP RIPWIRE_LOOKUP_STOP
fail=0
python3 -I - "$BIN" "$FIX" "$WORK" "$BASE" <<'PY' || fail=1
import os, re, shutil, subprocess, sys
BIN, FIX, WORK, BASE = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4]
bad = [0]
def ok(m): print("  PASS  " + m)
def no(m): print("  FAIL  " + m); bad[0] = 1

REPO = os.path.join(WORK, "torchopfix")
shutil.copytree(FIX, REPO)

def run(binary, argv):
    env = {k: v for k, v in os.environ.items() if not k.startswith("RIPWIRE_")}
    env.update(HOME=os.path.join(WORK, "home"), TMPDIR=os.path.join(WORK, "tmp") + "/")
    os.makedirs(env["TMPDIR"], exist_ok=True); os.makedirs(env["HOME"], exist_ok=True)
    p = subprocess.run([binary, REPO, "--no-cache"] + list(argv), cwd=REPO, env=env, capture_output=True, stdin=subprocess.DEVNULL, timeout=300)
    return p.returncode, p.stdout.decode("utf8", "replace")

def body(a): return re.sub(r"<!--.*?-->", "", a, flags=re.S)
def root_open(a):
    m = re.search(r"<[a-z][\w-]*\b[^>]*>", body(a))
    return m.group(0) if m else ""
def attr(tag, name):
    m = re.search(r' %s="([^"]*)"' % name, tag)
    return m.group(1) if m else None

seen = dict(pos=0, callers=0, ctl=0, off=0, base=0)

# (T1) POSITIVE: the registered reach row turns the coverage page off and names the literal search.
for kernel, reg in (("my_norm_kernel", "my_norm"), ("my_add_kernel", "my_add")):
    for legend in ([], ["--legend=full"]):
        label = "--impact=%s%s" % (kernel, " " + legend[0] if legend else "")
        rc, a = run(BIN, ["--impact=" + kernel] + legend)
        root = root_open(a)
        if rc != 0 or not root.startswith("<impact "):
            no("(T1) %s: rc=%d, no <impact> root" % (label, rc)); continue
        seen["pos"] += 1
        if "covered:" in a or attr(root, "stop") is not None:
            no("(T1) %s: prints a stop past a torch op registration: stop=%r" % (label, attr(root, "stop")))
        else:
            ok("(T1) %s: no stop= / covered:" % label)
        if attr(root, "next") == "--grep=" + reg:
            ok("(T1) %s: next=\"--grep=%s\"" % (label, reg))
        else:
            no("(T1) %s: next=%r, want --grep=%s" % (label, attr(root, "next"), reg))
        if attr(root, "reaches") == "1" and ('n="%s"' % reg) in body(a):
            ok("(T1) %s: reach row %s kept (reaches=1)" % (label, reg))
        else:
            no("(T1) %s: reach rows moved: reaches=%r" % (label, attr(root, "reaches")))

# (T2) --callers on the kernel: never the coverage clause.
for kernel in ("my_norm_kernel", "my_add_kernel"):
    rc, a = run(BIN, ["--callers=" + kernel])
    if rc != 0 or not root_open(a).startswith("<callers "):
        no("(T2) --callers=%s: rc=%d, no <callers> root" % (kernel, rc)); continue
    seen["callers"] += 1
    (no if "covered:" in a else ok)("(T2) --callers=%s: %s" % (kernel, "prints covered:" if "covered:" in a else "no covered:"))

# (T3) CONTROLS: no torch registration in the reach -> the coverage page stays.
for kernel in ("plain_kernel", "lone_kernel"):
    for legend in ([], ["--legend=full"]):
        argv = ["--impact=" + kernel] + legend
        label = " ".join(argv)
        rc, a = run(BIN, argv)
        root = root_open(a)
        if rc != 0 or not root.startswith("<impact "):
            no("(T3) %s: rc=%d, no <impact> root" % (label, rc)); continue
        seen["ctl"] += 1
        stop = attr(root, "stop") or ""
        if stop.startswith("covered: every function that reaches %s " % kernel) and attr(root, "next") == "--safe-delete=" + kernel:
            ok("(T3) %s: keeps stop=\"covered: …\" and next=--safe-delete=" % label)
        else:
            no("(T3) %s: control lost its page: stop=%r next=%r" % (label, stop, attr(root, "next")))
        if BASE:
            seen["base"] += 1
            brc, b = run(BASE, argv)
            (ok if (brc, b) == (rc, a) else no)("(T3) %s: %s the base binary" % (label, "byte-identical to" if (brc, b) == (rc, a) else "DIFFERS from"))

# (T4) OFF: the switch off leaves the positive answers as they were.
for kernel in ("my_norm_kernel", "my_add_kernel"):
    argv = ["--impact=" + kernel, "--exploratory-stop=off"]
    label = " ".join(argv)
    rc, a = run(BIN, argv)
    root = root_open(a)
    if rc != 0 or not root.startswith("<impact "):
        no("(T4) %s: rc=%d, no <impact> root" % (label, rc)); continue
    seen["off"] += 1
    if attr(root, "stop") is None and (attr(root, "next") or "").startswith("--safe-delete="):
        ok("(T4) %s: no stop=, next=--safe-delete= as before" % label)
    else:
        no("(T4) %s: stop=%r next=%r" % (label, attr(root, "stop"), attr(root, "next")))
    if BASE:
        seen["base"] += 1
        brc, b = run(BASE, argv)
        (ok if (brc, b) == (rc, a) else no)("(T4) %s: %s the base binary" % (label, "byte-identical to" if (brc, b) == (rc, a) else "DIFFERS from"))

# Premise: each arm judged something.
for k, want in (("pos", 4), ("callers", 2), ("ctl", 4), ("off", 2)):
    (ok if seen[k] == want else no)("premise: %s answers judged %d of %d" % (k, seen[k], want))
if BASE:
    (ok if seen["base"] == 6 else no)("premise: base comparisons %d of 6" % seen["base"])
sys.exit(1 if bad[0] else 0)
PY
if [ "$fail" -ne 0 ]; then echo "torchopstopcheck: FAIL"; exit 1; fi
echo "torchopstopcheck: PASS"
