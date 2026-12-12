#!/usr/bin/env bash
# torchopstopcheck.sh — FALSE-STOP-TORCHOP regression lock: an --impact answer whose reach holds a C/C++ function a PyTorch op
# registration names (ops.impl inside a TORCH_LIBRARY* block, or TORCH_BOX(&fn)) never says "covered:" (WRONG-STOP = 0; vllm
# --impact=rms_norm_kernel printed "covered: … nothing further to search" before 0.7.2). On Train C two shipped features
# together make that answer honest, and this gate pins their composition, not a third rule: TORCH-OP-BRIDGE (ingest: the Python
# torch.ops.<ns>.<op>() call reaches the registered C++ function, so the reach crosses into Python) and VALUE-REF-STOP (#1027,
# src/lookupstop.h impactValueCutClause: the registered launcher is used as a value, so stop= names that cut, not coverage).
# The lane's own src change (a --grep= next= that kept the coverage page off) is not carried: with both features on, it no
# longer changed whether a stop printed, only which continuation next= named.
# Fixture: test/torchopfix (a TORCH_LIBRARY_EXPAND ops.impl, a STABLE_TORCH_LIBRARY_IMPL TORCH_BOX, an ordinary C++ chain, and a
# function handed to a non-torch .impl() outside any TORCH_LIBRARY block). COMMON_RULES GATE-CONTRACT items 1, 2, 7, 10.
# ARMS
#   (T1)  POSITIVE: --impact=my_norm_kernel (ops.impl) and --impact=my_add_kernel (TORCH_BOX), both legend postures: no
#         "covered:"; cut_at_value_ref= names the registered launcher and stop= is its cut clause; the reach holds a Python row
#         (py/, through the bridge).
#   (T2)  --callers on the kernels never prints "covered:".
#   (T3)  CONTROLS: --impact=plain_kernel (an ordinary C++ chain) keeps stop="covered: …" and next="--safe-delete=…";
#         --impact=lone_kernel (a non-torch r.impl()) is a value cut at lone_fn, never "covered:".
#   (T4)  OFF: --exploratory-stop=off on the positive set prints no stop= and next="--safe-delete=…".
#   With RIPWIRE_BASE_BIN set (a binary from before the value cut): the unchanged T3 control (plain_kernel) is byte-identical to
#   it, and each T4 answer is identical once the cut's own additions (cut_at_value_ref=, value_ref_cuts= and their legend clause)
#   are taken out of both; lone_kernel's answer is the cut's new contract, judged by T3 alone (CR #1030).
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

# the value cut's own additions to an answer: its two attributes and its legend clause (T4 keeps the cut field; off drops only stop=)
def without_cut(a):
    a = re.sub(r' (cut_at_value_ref|value_ref_cuts)="[^"]*"', "", a)
    return re.sub(r" cut_at_value_ref=F: .*?value_ref_cuts=N: N such functions\.", "", a, flags=re.S)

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

# (T1) POSITIVE: the registered launcher is the named value cut; the reach crosses into Python; never "covered:".
for kernel, reg in (("my_norm_kernel", "my_norm"), ("my_add_kernel", "my_add")):
    for legend in ([], ["--legend=full"]):
        label = "--impact=%s%s" % (kernel, " " + legend[0] if legend else "")
        rc, a = run(BIN, ["--impact=" + kernel] + legend)
        root = root_open(a)
        if rc != 0 or not root.startswith("<impact "):
            no("(T1) %s: rc=%d, no <impact> root" % (label, rc)); continue
        seen["pos"] += 1
        stop = attr(root, "stop") or ""
        if "covered:" in a:
            no("(T1) %s: prints covered: past a torch op registration: stop=%r" % (label, stop))
        elif attr(root, "cut_at_value_ref") == reg and stop.startswith("cut at a value use: %s " % reg) and ("--callers=" + reg) in stop:
            ok("(T1) %s: no covered:; cut_at_value_ref=%s and its cut clause" % (label, reg))
        else:
            no("(T1) %s: want the value cut at %s: cut_at_value_ref=%r stop=%r" % (label, reg, attr(root, "cut_at_value_ref"), stop))
        if re.search(r'<s [^>]*p="py/', body(a)):
            ok("(T1) %s: the reach holds a Python row (torch-op bridge), reaches=%s" % (label, attr(root, "reaches")))
        else:
            no("(T1) %s: no Python row in the reach (the torch-op bridge edge is gone): reaches=%r" % (label, attr(root, "reaches")))

# (T2) --callers on the kernel: never the coverage clause.
for kernel in ("my_norm_kernel", "my_add_kernel"):
    rc, a = run(BIN, ["--callers=" + kernel])
    if rc != 0 or not root_open(a).startswith("<callers "):
        no("(T2) --callers=%s: rc=%d, no <callers> root" % (kernel, rc)); continue
    seen["callers"] += 1
    (no if "covered:" in a else ok)("(T2) --callers=%s: %s" % (kernel, "prints covered:" if "covered:" in a else "no covered:"))

# (T3) CONTROLS: no registration in the reach -> the coverage page stays; a non-torch registry is a value cut, never coverage.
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
        if kernel == "plain_kernel":
            good = stop.startswith("covered: every function that reaches %s " % kernel) and attr(root, "next") == "--safe-delete=" + kernel
            want = "keeps stop=\"covered: …\" and next=--safe-delete="
        else:
            good = "covered:" not in a and attr(root, "cut_at_value_ref") == "lone_fn" and stop.startswith("cut at a value use: lone_fn ")
            want = "the value cut at lone_fn, no covered:"
        (ok if good else no)("(T3) %s: %s%s" % (label, want, "" if good else " -- got stop=%r next=%r" % (stop, attr(root, "next"))))
        if BASE and kernel == "plain_kernel":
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
        same = ( brc, without_cut( b ) ) == ( rc, without_cut( a ) )
        (ok if same else no)("(T4) %s: %s the base binary, the cut's additions aside" % (label, "identical to" if same else "DIFFERS from"))

# Premise: each arm judged something.
for k, want in (("pos", 4), ("callers", 2), ("ctl", 4), ("off", 2)):
    (ok if seen[k] == want else no)("premise: %s answers judged %d of %d" % (k, seen[k], want))
if BASE:
    (ok if seen["base"] == 4 else no)("premise: base comparisons %d of 4" % seen["base"])
sys.exit(1 if bad[0] else 0)
PY
if [ "$fail" -ne 0 ]; then echo "torchopstopcheck: FAIL"; exit 1; fi
echo "torchopstopcheck: PASS"
