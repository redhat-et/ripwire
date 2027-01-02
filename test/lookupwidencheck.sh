#!/usr/bin/env bash
# lookupwidencheck.sh — LOOKUP-WIDEN + HOW-NOT-DEFS-ROUTE + DEFS-ROUTE-NOSTOP (owner 12-04; src/lookupgate.h widenedClass, src/forroute.h
# multiPartQuestion / pastDefinition and rule 2 whereDefinedRule, src/verbs_forroute.h assembleRoutedHead, src/lookupwidenswitch.h):
# a question the cue rule reads as exploratory is a LOOKUP (page 1 at the 7,000 B lookup cap) on W1-W4, never under the multi-part
# guards G1/G2/G5, the import form G3 or an add request G4; a multi-part where-defined question is never routed to --defs (the ranked
# page answers it); a routed where-defined answer is a stop page only when the question asks for the definition alone.
# Design of record: tmp/orch-1204/explore-cap/RESULT.md Q3 (stage 0) + BUILD_ADDONS.md items 1, 4, 6.
# ARMS (each counts what it saw and FAILS on zero)
#   (W)  WIDENED: W1-W4 questions about this repo's symbols, exploratory to the cue rule, whose OFF page 1 is over 7,000 B (premise):
#        ON, page 1 states budget_bytes="7000" (paged) or fits 7,000 B unpaged, and not under RIPWIRE_LOOKUP_WIDEN=0 (read with
#        RIPWIRE_TINY_SHAPE=0: the tiny shape serves a named location unpaged)
#   (G)  GUARDED: the same names under G1 (two wh-words), G2 (how/why/trace), G3 (the import form), G4 (an add request) and G5 (a wh-clause
#        after the definition word) are served ON byte for byte as under RIPWIRE_LOOKUP_WIDEN=0 (the widening adds no class)
#   (H)  HOW-NOT-DEFS-ROUTE: the dev and held-out questions that 0.7.1 routed to --defs with a wrong stop= (mf2-axum-02, mf2-pydantic-09,
#        cu-09, cu-10, cu-15, nl5-zed-03, nl5-zed-06, nl5-django-09) and cu-13 (a correct stop given up), verbatim, on a fixture that
#        defines their subjects: OFF routes each to --defs (premise, counted); ON routes none of them there and no ON page carries stop=
#   (S)  STOP KEPT: a one-name "Where is `X` defined?" still routes to --defs and keeps its stop= ON
#   (B)  NOSTOP: "Where is `X` defined, and is it exported?" (another part, no wh-word) still routes to --defs ON, without stop=
#   (I)  IMPACT ROUTES: the cu-21, cu-22, cu-23 questions (routed --impact) are ON as OFF, except that ON never carries stop= (each is
#        multi-part: MP below)
#   (F1) RE-EXPORT / MULTI-PART (REV-071): "where defined + which re-export hops" and "defined, and how many hops does its import chain
#        take" get the ranked page (no route, no stop=); "defined and what is affected transitively" carries no stop= on any route;
#        "defined in tr/trace/…" (one part: `trace` is a path segment) routes to --defs with its stop=
#   (F2) NOSTOP: "Is `X` exported, and where is it defined?" and "Where is `X` defined? Does it handle …" carry no stop=
#   (F3) the five REV-071 change / prose questions (fix …, rename … and update …, who uses GitHub …, definition(s) of …, what depends on
#        … (e.g. …)) on this repo are served ON byte for byte as OFF (the widening adds no class)
#   (F4) a multi-part where-defined question the CUE rule classes as a lookup ("Where is `budgetedPlan` defined and why …"), flagless and
#        --legend=compact: ON page 1 states no budget_bytes="7000" and no stop=; OFF --legend=compact states it (premise)
#   (F5) "Where is `which` defined?" and "In the live server, where is `X` defined?" route to --defs with stop= (backtick words and a
#        leading locative clause are not parts)
#   (O)  OFF: with LOOKUPWIDEN_BASE_BIN set (a build of the parent commit), RIPWIRE_LOOKUP_WIDEN=0 is byte-identical to it on every call
#   (R)  every run exited 0; (X) every ON page is well formed (xmllint)
#   (C)  WARM == COLD: three of the calls above (a W question ON, a G question OFF on this repo, an H question on the fixture) asked
#        again on the warm cache are byte for byte (stdout, stderr, rc) the --no-cache answer; each warm call's cache already holds a
#        blob (premise, counted). LOOKUPWIDEN_PROVE_ALL=1 makes EVERY call of the gate that check (a one-time proof, ~2x the wall).
#        One stderr line is exempt, by name: a cached run arms the git STAMP record (gitstampcache.h Session::arm, which --no-cache
#        never arms), and when the record is in doubt (a git config that mentions `include`, even in a branch name) a plain build
#        discloses "no STAMP record this run" on stderr. That line says the answer is unchanged; every other byte must match.
# ONE INDEX PER (BINARY, REPO). Every call used to pass --no-cache, so each of the 38 calls on this repo (82 in all, 123 with the
# base build) cold-indexed all of it (~13 s a call locally; 620-1140 s on CI, rc=124 at the 1200 s budget on plain legs). Each
# (binary, repo) pair now gets its own RIPWIRE_CACHE_DIR under $WORK (cachedir.h: it outranks TMPDIR and XDG_CACHE_HOME, so the
# user's cache is never read or written), and the first call on a pair writes the index the rest read. Separate dirs because a blob
# another build wrote is refused with a stderr notice (ingest_cache.h), which (O) compares. Nothing goes stale: the fixture is
# written whole before its first call, and no arm edits a tree it has indexed (a restored blob is re-validated against the tree in
# any case: the (C) contract).
# RED FIRST: on the parent build (W), (G)'s premise, (H) and (B) fail; on 58289f5da (F1), (F2), (F3), (F4), (F5) and (I)'s stop fail.
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${RIPWIRE_BIN:-${1:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN -- build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" lookupwidencheck   # a binary that cannot run fails every arm: stop before them
command -v python3 >/dev/null 2>&1 || { echo "lookupwidencheck: python3 required"; exit 2; }
command -v xmllint >/dev/null 2>&1 || { echo "lookupwidencheck: xmllint required"; exit 2; }
WORK="$( mktemp -d )"; trap 'rm -rf "$WORK"' EXIT
echo "lookupwidencheck: BIN=$BIN BASE=${LOOKUPWIDEN_BASE_BIN:-<none: (O) is skipped>}"
unset RIPWIRE_LOOKUP_WIDEN RIPWIRE_CLASS_BUDGET RIPWIRE_PAGE_BUDGET RIPWIRE_LOOKUP_STOP
cd "$ROOT" || exit 2
python3 -I - "$BIN" "$WORK" "${LOOKUPWIDEN_BASE_BIN:-}" "$ROOT" "${LOOKUPWIDEN_PROVE_ALL:-0}" <<'PY'
import os, re, subprocess, sys
BIN, WORK, BASE, ROOT, PROVE_ALL = sys.argv[1:6]
PROVE_ALL = PROVE_ALL == "1"
fails = 0
seen = {k: 0 for k in ("W", "G", "Hp", "H", "S", "B", "I", "O", "F1", "F2", "F3", "F4", "F5", "C", "Cw")}
def say(good, msg):
    global fails
    print(("  PASS  " if good else "  FAIL  ") + msg)
    fails += 0 if good else 1
def fixture(name, files):
    d = os.path.join(WORK, name)
    for p, t in files.items():
        f = os.path.join(d, p); os.makedirs(os.path.dirname(f), exist_ok=True)
        open(f, "w").write(t)
    return d
caches, colds = {}, [0]
def cache_of(binp, repo):   # one private cache dir per (binary, repo): no build reads another's index, no repo another's
    if (binp, repo) not in caches: caches[(binp, repo)] = os.path.join(WORK, "cache", f"c{len(caches)}")
    return caches[(binp, repo)]
def warmed(cache):   # the cache already holds an index blob (the warm call below reads it, not a cold parse)
    return any(fs for _, _, fs in os.walk(os.path.join(cache, "ripwire")))
def call(binp, repo, argv, off, extra, cache, cold=False):
    env = {k: v for k, v in os.environ.items() if not k.startswith("RIPWIRE_")}
    env.update(extra or {})
    env.update(HOME=os.path.join(WORK, "home"), TMPDIR=os.path.join(WORK, "tmp") + "/", RIPWIRE_CACHE_DIR=cache)
    for d in (env["TMPDIR"], env["HOME"], cache): os.makedirs(d, exist_ok=True)
    if off: env["RIPWIRE_LOOKUP_WIDEN"] = "0"
    return subprocess.run([binp, repo] + (["--no-cache"] if cold else []) + argv, cwd=repo, env=env, capture_output=True, stdin=subprocess.DEVNULL, timeout=600)
def cold_same(binp, repo, argv, off, extra, warm, was_warm, label):   # (C): the warm answer is the --no-cache answer, byte for byte
    colds[0] += 1   # the cold call gets a fresh empty cache dir too: --no-cache skips the index, and nothing else carries over
    cold = call(binp, repo, argv, off, extra, os.path.join(WORK, "cold", f"k{colds[0]}"), cold=True)
    seen["C"] += 1; seen["Cw"] += 1 if was_warm else 0
    werr = [l for l in warm.stderr.splitlines(keepends=True) if b"no STAMP record this run" not in l]
    say(warm.returncode == 0 and cold.returncode == 0   # two identical failures (both killed, both refused) are not a match
        and (warm.stdout, b"".join(werr)) == (cold.stdout, cold.stderr),
        f"(C) {label}{' OFF' if off else ''}: the {'warm' if was_warm else 'first (index-writing)'} call is byte-identical to --no-cache"
        f" (stdout {len(warm.stdout)} B {'=' if warm.stdout == cold.stdout else '!='}, rc {warm.returncode}/{cold.returncode},"
        f" stderr {len(werr)}/{len(cold.stderr.splitlines())} lines, {len(warm.stderr.splitlines()) - len(werr)} STAMP line exempt)")
def run(binp, repo, argv, off=False, extra=None):
    cache = cache_of(binp, repo); was_warm = warmed(cache)
    p = call(binp, repo, argv, off, extra, cache)
    if p.returncode != 0: say(False, f"(R) rc={p.returncode} {argv[:1]}")
    if PROVE_ALL: cold_same(binp, repo, argv, off, extra, p, was_warm, argv[0][:70])
    return p
def root(a):
    body = re.sub(r"<!--.*?-->", "", a, flags=re.S)
    m = re.search(r"<[a-z][\w-]*\b[^>]*>", body); return m.group(0) if m else ""
def attr(tag, a):
    m = re.search(r"\s" + a + r'="([^"]*)"', tag); return m.group(1) if m else None
def nostop(a):   # a page less every stop= attribute and the legend's stop= clause (lookupstop.h applyStopPage adds both)
    return re.sub(r"stop=: [^;]*; search only past it\. ", "", re.sub(r' stop="[^"]*"', "", a))
def routed_defs(a): return re.search(r'<route [^>]*--defs=', a) is not None
def routed(a): return re.search(r'<route ', a) is not None
def routed_impact(a): return re.search(r'<route [^>]*--impact=', a) is not None
def wf(label, a):
    x = subprocess.run(["xmllint", "--noout", "-"], input=a.encode(), capture_output=True)
    say(x.returncode == 0, f"(X) {label}: well formed")
def pair(repo, argv, label, extra=None):
    on, off = run(BIN, repo, argv, extra=extra), run(BIN, repo, argv, off=True, extra=extra)
    if BASE:
        b = run(BASE, repo, argv, extra=extra)
        say(b.stdout == off.stdout and b.stderr == off.stderr and b.returncode == off.returncode, f"(O) {label}: RIPWIRE_LOOKUP_WIDEN=0 is byte-identical to the base build")
        seen["O"] += 1
    wf(label, on.stdout.decode("utf8", "replace"))
    return on.stdout.decode("utf8", "replace"), off.stdout.decode("utf8", "replace")

# ── (W) / (G): this repository's own symbols; the lookup cap is read off a paged page 1's budget_bytes= ──────────────────────────
W = [("serveForPage definition", "W1"), ("function serveForPage", "W3"), ("serveForPage", "W3"), ("who launches serveForPage", "W2"),
     ("impact of changing budgetedPlan in src/forpages.h", "W4"), ("what breaks if capPlan changes", "W4")]
G = [("where is budgetedPlan defined and which caller passes classCap", "G1"), ("how does budgetedPlan cut page 1", "G2"),
     ("budgetedPlan definition and its call chain", "G2"), ("where is budgetedPlan imported from forpages.h", "G3"),
     ("add a new budgetedPlan definition for maps", "G4"), ("budgetedPlan defined, and where does serveForPage read it", "G5")]
for q, rule in W:
    # the tiny shape (fortinyshape.h) answers a named location in one unpaged page, so the class is read with it off
    on, off = pair(ROOT, ["--for=" + q], q, extra={"RIPWIRE_TINY_SHAPE": "0"})
    bon, boff = attr(root(on), "budget_bytes"), attr(root(off), "budget_bytes")
    non, noff = len(on.encode()), len(off.encode())
    # the lookup cap shows either as a paged page 1 stating budget_bytes="7000", or (one page, no paging) as a page 1 the class
    # budget's degrade steps fit under 7,000 B where the exploratory page 1 does not; a subject whose answer fits 7,000 B either
    # way shows no cap at all, so each question is picked with an OFF page 1 over 7,000 B (premise, asserted)
    say(noff > 7000, f"(W) {rule} {q!r}: premise: the OFF page 1 is {noff} B, over the 7,000 B lookup cap")
    say(boff != "7000" and (bon == "7000" or (bon is None and non <= 7000 < noff)),
        f"(W) {rule} {q!r}: ON page 1 {non} B budget_bytes={bon}, OFF page 1 {noff} B budget_bytes={boff}")
    seen["W"] += 1
# REV-071 F3: change requests and prose that the widening read as lookups
G += [("fix the bug in serveForPage where the declared cap is ignored on page 2", "F3"), ("rename forClassCapBytes and update its callers and tests", "F3"),
      ("who uses GitHub tokens", "F3"), ("definition(s) of the main paging loop", "F3"), ("what depends on the page budget (e.g. the legend)", "F3")]
for q, rule in G:
    on, off = pair(ROOT, ["--for=" + q], q)
    if rule == "F3": seen["F3"] += 1
    # the widening adds nothing here: ON is OFF (a cap the cue rule already sets, as on the G3 "where is X imported from" form, stays)
    say(on == off, f"({'F3' if rule == 'F3' else 'G'}) {rule} {q!r}: ON is OFF byte for byte (budget_bytes={attr(root(on), 'budget_bytes')}, {len(on)} B)")
    seen["G"] += 1

# REV-071 F4: the cue class under the shared guard
for q in ("Where is `budgetedPlan` defined and why does it cut page 1?",):
    for extra in ([], ["--legend=compact"]):
        on, off = pair(ROOT, ["--for=" + q] + extra, q + " " + " ".join(extra))
        bon, boff = attr(root(on), "budget_bytes"), attr(root(off), "budget_bytes")
        # the flagless OFF call is the --defs route (no page budget); the cue rule's lookup cap shows on the spelled-legend page
        if extra:
            say(boff == "7000", f"(F4) {q!r} {extra}: premise: OFF page 1 states budget_bytes={boff} (the cue rule's lookup cap)")
        say(bon != "7000" and attr(root(on), "stop") is None, f"(F4) {q!r} {extra}: ON page 1 budget_bytes={bon} (not the lookup cap), stop={attr(root(on), 'stop')!r}")
        seen["F4"] += 1

# ── (H) / (S) / (B) / (I): a fixture that defines the dev rows' subjects ───────────────────────────────────────────────────────────
fx = fixture("rows", {
 "axum/src/json.rs": "pub struct Json<T>(pub T);\n\npub fn missing_json_content_type() -> &'static str {\n    \"Expected request with `Content-Type: application/json`\"\n}\n\nimpl<T> Json<T> {\n    pub fn reject() -> u16 {\n        if missing_json_content_type().is_empty() { 0 } else { 415 }\n    }\n}\n",
 "pydantic/config.py": "class ConfigDict(dict):\n    pass\n\nclass ConfigWrapper:\n    frozen: bool = False\n\n    def merge(self, *sources):\n        for s in sources:\n            self.frozen = s.get('frozen', self.frozen)\n        return self\n\nclass BaseModel:\n    model_config = ConfigDict()\n\n    def __setattr__(self, name, value):\n        if ConfigWrapper().frozen:\n            raise TypeError(name)\n",
 "particles/particles_kernel.cuh": "struct SimParams\n{\n    float gravity;\n    float particleRadius;\n};\n\n__constant__ SimParams cudaParams;\n",
 "particles/particleSystem.cu": "#include \"particles_kernel.cuh\"\n\nvoid setParameters(SimParams *hostParams)\n{\n    cudaMemcpyToSymbol(cudaParams, hostParams, sizeof(SimParams));\n}\n",
 "convolution/convolutionSeparable.cu": "#define KERNEL_RADIUS 8\n#define KERNEL_LENGTH (2 * KERNEL_RADIUS + 1)\n__constant__ float c_Kernel[KERNEL_LENGTH];\n\nvoid setConvolutionKernel(float *h_Kernel)\n{\n    cudaMemcpyToSymbol(c_Kernel, h_Kernel, KERNEL_LENGTH * sizeof(float));\n}\n",
 "reduction/reduction_kernel.cuh": "template <class T>\nstruct SharedMemory\n{\n    __device__ inline operator T *()\n    {\n        extern __shared__ int __smem[];\n        return (T *)__smem;\n    }\n};\n\ntemplate <>\nstruct SharedMemory<double>\n{\n    __device__ inline operator double *()\n    {\n        extern __shared__ double __smem_d[];\n        return (double *)__smem_d;\n    }\n};\n",
 "nbody/bodysystemcuda.h": "template <typename T>\nstruct DeviceData\n{\n    T *dPos[2];\n    T *dVel;\n};\n\ntemplate <typename T>\nvoid integrateNbodySystem(DeviceData<T> *deviceData, float deltaTime);\n",
 "zed/rpc/proto.rs": "pub struct BufferReloaded {\n    pub buffer_id: u64,\n}\n\npub struct RunDebugLocators {\n    pub session_id: u64,\n}\n",
 "zed/project/buffer_store.rs": "use crate::rpc::proto::BufferReloaded;\n\npub fn handle_buffer_reloaded(msg: BufferReloaded) -> u64 {\n    msg.buffer_id\n}\n",
 "zed/project/dap_store.rs": "use crate::rpc::proto::RunDebugLocators;\n\npub fn handle_run_debug_locators(msg: RunDebugLocators) -> u64 {\n    msg.session_id\n}\n",
 "django/contrib/auth/signals.py": "class Signal:\n    def connect(self, receiver):\n        pass\n\nuser_logged_in = Signal()\n",
 "django/contrib/auth/models.py": "from .signals import user_logged_in\n\nclass User:\n    last_login = None\n\ndef update_last_login(sender, user, **kwargs):\n    user.last_login = 1\n\nuser_logged_in.connect(update_last_login)\n",
 "web/util.ts": "export function uniqueLookupFn(a: number): number {\n  return a + 1;\n}\n",
 "web/app.ts": "import { uniqueLookupFn } from './util';\n\nexport function run(): number {\n  return uniqueLookupFn(2);\n}\n",
 "tr/trace/tracefmt.ts": "export function traceScopedFn(a: number): number {\n  return a - 1;\n}\n",
 "web/which.ts": "export function which(a: number): number {\n  return a * 2;\n}\n\nexport function pick(): number {\n  return which(3);\n}\n",
 "Common/helper_cuda.h": "inline int _ConvertSMVer2Cores(int major, int minor)\n{\n    return major * 64 + minor;\n}\n\ninline int gpuGetMaxGflopsDeviceId()\n{\n    return _ConvertSMVer2Cores(8, 0);\n}\n",
 "Common/helper_cuda_drvapi.h": "#include <sstream>\ninline bool findFatbinPath(const char *module_file, std::ostringstream &out)\n{\n    out << module_file;\n    return true;\n}\n",
 "samples/deviceQuery.cpp": "#include \"../Common/helper_cuda.h\"\n#include \"../Common/helper_cuda_drvapi.h\"\nint main()\n{\n    std::ostringstream o;\n    findFatbinPath(\"m\", o);\n    return gpuGetMaxGflopsDeviceId() + _ConvertSMVer2Cores(7, 5);\n}\n",
})
H = [("mf2-axum-02", 'A client posting to a handler that takes `Json<T>` gets HTTP 415 with the body "Expected request with `Content-Type: application/json`". Where is this text defined, which code decides to return it, and what turns it into the HTTP response?'),
     ("mf2-pydantic-09", "`class Base(BaseModel): model_config = ConfigDict(frozen=True)` and `class Child(Base, frozen=False): x: int`. Which `frozen` value does Child end up with, where are the config sources merged and in what priority, where is the default defined, and where is the value read when `child.x = 1` is attempted?"),
     ("cu-09", "The particles kernels read `cudaParams.gravity`, `cudaParams.particleRadius`, etc. Where is `cudaParams` defined, what is its type and where is that type defined, and how do host values get into it?"),
     ("cu-10", "In the convolutionSeparable sample, the row and column kernels multiply by `c_Kernel[...]`. Where is `c_Kernel` defined, what sets its size, and which host code fills it?"),
     ("cu-13", "nbody's `integrateNbodySystem<T>(DeviceData<T> *deviceData, ...)` takes a `DeviceData<T>`. Where is `DeviceData` defined? Is there more than one definition, and which translation units see which?"),
     ("cu-15", "The reduction sample's kernels do `T *sdata = SharedMemory<T>();`. Where is that `SharedMemory` defined, what does it return, and why is there a separate version for `double`?"),
     ("nl5-zed-03", "In a Zed collaboration session, where is the `BufferReloaded` message defined, and where does a guest's buffer store register and handle it"),
     ("nl5-zed-06", "the `RunDebugLocators` RPC message defined, and where does the debugger's DAP store register and handle it on the host"),
     ("nl5-django-09", "the `user_logged_in` signal defined, where is it connected so that a login updates `last_login`, and where is the receiver that does the update")]
for rid, q in H:
    on, off = pair(fx, ["--for=" + q], rid)
    if routed_defs(off):
        seen["Hp"] += 1
        say(not routed_defs(on) and attr(root(on), "stop") is None,
            f"(H) {rid}: OFF routes to --defs (stop={attr(root(off), 'stop') is not None}); ON routed to --defs={routed_defs(on)}, stop={attr(root(on), 'stop')!r}")
        seen["H"] += 1
    else:
        print(f"  ....  {rid}: OFF does not route to --defs on this fixture (no premise; ON stop={attr(root(on), 'stop')!r})")
        say(attr(root(on), "stop") is None, f"(H) {rid}: ON carries no stop=")
say(seen["Hp"] >= 5, f"(H) premise: {seen['Hp']} of {len(H)} questions route to --defs under the switch off (at least 5)")
on, _ = pair(fx, ["--for=Where is `uniqueLookupFn` defined?"], "one-name where-defined")
say(routed_defs(on) and (attr(root(on), "stop") or "").startswith("exact"), f"(S) a one-name where-defined question routes to --defs with stop={attr(root(on), 'stop')!r}")
seen["S"] += 1
on, off = pair(fx, ["--for=Where is `uniqueLookupFn` defined, and is it exported?"], "where-defined + another part")
say(routed_defs(on) and attr(root(on), "stop") is None and attr(root(off), "stop") is not None,
    f"(B) a where-defined question with another part routes to --defs without stop= (ON stop={attr(root(on), 'stop')!r}, OFF stop={attr(root(off), 'stop') is not None})")
seen["B"] += 1
I = [("cu-21", "I want to change the signature of `_ConvertSMVer2Cores` in Common/helper_cuda.h. What calls it directly, and what depends on it indirectly?"),
     ("cu-22", "If I change `findFatbinPath` in Common/helper_cuda_drvapi.h (say, return the fatbin bytes instead of filling an ostringstream), which samples have to change, and what does it depend on?"),
     ("cu-23", "What depends on `gpuGetMaxGflopsDeviceId` in Common/helper_cuda.h — direct callers and the main indirect path? Roughly how many samples would be affected by a behaviour change?")]
for rid, q in I:
    on, off = pair(fx, ["--for=" + q], rid)
    # a multi-part question is never a stop page (REV-071 F1); the route is OFF's (the stop page's own form aside, applyStopPage)
    # OFF's stop page is the same page plus its stop= attribute and that attribute's legend clause: compare the whole page with both
    # taken out (CodeRabbit #1009 #16: with OFF stop=, equality used to reduce to two route booleans and compared no row)
    same = on == off or (attr(root(off), "stop") is not None and on == nostop(off) and routed_impact(on) == routed_impact(off) and routed(on) == routed(off))
    say(same and attr(root(on), "stop") is None,
        f"(I) {rid}: ON is OFF but for stop= (route={routed(on)}, ON stop={attr(root(on), 'stop')!r}, OFF stop={attr(root(off), 'stop') is not None}, {len(on)} B)")
    seen["I"] += 1
# ── (F1) / (F2) / (F5) on the same fixture ──
for q, want in (("Where is `uniqueLookupFn` defined and which re-export hops does the import pass through?", "ranked"),
                ("Where is `uniqueLookupFn` defined, and how many hops does its import chain take?", "ranked"),
                ("Where is `uniqueLookupFn` defined and what is affected transitively?", "nostop"),
                ("Where is `traceScopedFn` defined in tr/trace/tracefmt.ts?", "defs-stop")):
    on, off = pair(fx, ["--for=" + q], q)
    st = attr(root(on), "stop")
    good = {"ranked": not routed(on) and st is None, "nostop": st is None,
            "defs-stop": routed_defs(on) and not routed_impact(on) and (st or "").startswith("exact")}[want]
    say(good, f"(F1) {q!r}: want {want}; ON route={re.search(r'<route [^>]*', on).group(0)[:60] if routed(on) else None!r} stop={st!r}")
    seen["F1"] += 1
for q in ("Is `uniqueLookupFn` exported, and where is it defined?", "Where is `uniqueLookupFn` defined? Does it handle an empty question?"):
    on, off = pair(fx, ["--for=" + q], q)
    say(attr(root(on), "stop") is None, f"(F2) {q!r}: ON routed={routed(on)} stop={attr(root(on), 'stop')!r}")
    seen["F2"] += 1
for q in ("Where is `which` defined?", "In the live server, where is `uniqueLookupFn` defined?"):
    on, off = pair(fx, ["--for=" + q], q)
    say(routed_defs(on) and (attr(root(on), "stop") or "").startswith("exact"), f"(F5) {q!r}: ON routed to --defs={routed_defs(on)} stop={attr(root(on), 'stop')!r}")
    seen["F5"] += 1
# ── (C) WARM == COLD: one call from each tree's families, asked again warm and once with --no-cache (three cold calls) ──
for repo, argv, off, extra, label in ((ROOT, ["--for=" + W[0][0]], False, {"RIPWIRE_TINY_SHAPE": "0"}, f"(W) {W[0][1]}"),
                                      (ROOT, ["--for=" + G[1][0]], True, None, f"(G) {G[1][1]}"),
                                      (fx, ["--for=" + H[0][1]], False, None, f"(H) {H[0][0]}")):
    cache = cache_of(BIN, repo); was_warm = warmed(cache)
    say(was_warm, f"(C) {label}: premise: its cache dir already holds the index the arms above wrote")
    cold_same(BIN, repo, argv, off, extra, call(BIN, repo, argv, off, extra, cache), was_warm, label)
print("  counts: " + " ".join(f"{k}={v}" for k, v in seen.items()))
for k, what in (("W", "widened questions"), ("G", "guarded questions"), ("H", "multi-part where-defined questions OFF routes"), ("S", "one-name stop pages"),
                ("B", "another-part where-defined pages"), ("I", "impact routes"), ("F1", "re-export / multi-part routes"), ("F2", "two-part where-defined pages"),
                ("F3", "change / prose questions"), ("F4", "multi-part cue-class questions"), ("F5", "one-part stop pages"),
                ("Cw", "warm calls compared with --no-cache")):
    say(seen[k] > 0, f"({k}) {what}: {seen[k]} seen (an arm that saw nothing fails)")
print("lookupwidencheck: " + ("PASS" if fails == 0 else f"FAIL ({fails})"))
sys.exit(1 if fails else 0)
PY
