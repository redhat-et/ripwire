#!/usr/bin/env python3
"""Run every test/*check.sh gate in parallel and report pass/fail.

The repo's own test/regression.sh runs ~210 gates in ONE sequential for-loop, which
exceeds the agent harness time ceiling. This runs the same scripts concurrently so a
full verification fits in one window. It does NOT modify regression.sh.

usage: pargates.py <repo-root> <ripwire-bin> [-j N] [--only substr] [--json out.json]
                   [--shard K/N] [--shard-plan] [--budget-scale F] [--exclude-list FILE]
                   [--alone-retry | --no-alone-retry]
"""
import atexit
import concurrent.futures as cf
import hashlib
import json
import os
import re
import shutil
import signal
import stat
import subprocess
import sys
import tempfile
import threading
import time

root = os.path.abspath(sys.argv[1])
binp = os.path.abspath(sys.argv[2])
jobs = 6
only = None
jsonout = None
shard = None          # (k, n): run only the k-th of n deterministic slices of the gate list
shard_plan = False    # print every slice's membership and predicted weight, run nothing
budget_scale = 1.0    # scales the DEFAULT budget; a declared override acts as a FLOOR under it -- CI passes >1
exclude_list = None   # a committed file naming gates this leg does not run (one per line, # comments)
alone_retry = None    # None: on for --shard runs, off otherwise -- see ALONE RETRY below
args = sys.argv[3:]
for i, a in enumerate(args):
    if a == "-j":
        jobs = int(args[i + 1])
    elif a == "--only":
        only = args[i + 1]
    elif a == "--json":
        jsonout = args[i + 1]
    elif a == "--shard":
        k, n = args[i + 1].split("/")
        shard = (int(k), int(n))
        if not (1 <= shard[0] <= shard[1]):
            sys.exit(f"--shard K/N needs 1 <= K <= N, got {args[i + 1]}")
    elif a == "--shard-plan":
        shard_plan = True
    elif a == "--exclude-list":
        exclude_list = args[i + 1]
    elif a == "--alone-retry":
        alone_retry = True
    elif a == "--no-alone-retry":
        alone_retry = False
    elif a == "--budget-scale":
        budget_scale = float(args[i + 1])
        if budget_scale <= 0:
            sys.exit(f"--budget-scale needs a positive factor, got {args[i + 1]}")

testdir = os.path.join(root, "test")
# item 7 (§B12 polish round): os.listdir returns dotfiles too (unlike a shell glob without dotglob), so a
# leftover probe script such as a gate's own `.gateprobe.*.sh` scratch file would be discovered and RUN AS
# A GATE. Skip anything starting with "." — a real gate is never a dotfile.
gates = sorted(f for f in os.listdir(testdir) if f.endswith(".sh") and not f.startswith("."))
# regression.sh is the driver itself; det-gate is invoked inside it.
skip = {"regression.sh"}
gates = [g for g in gates if g not in skip]
all_gates = list(gates)       # before --only / --exclude-list / --shard: what a committed gate-name list is checked against
if only:
    gates = [g for g in gates if only in g]

# --exclude-list: a leg may decline a NAMED set of gates, and only by pointing at a committed file whose
# every line says which gate and why. The use it exists for (2026-09-07): the macOS plain leg -- an -O0
# binary on a 3-core runner -- was the critical path of the whole workflow at 33-37 min, and its four
# slowest gates (binoverridecheck, knownitemcheck, ripwirepubliccheck, xmlwellformed) assert nothing
# platform-specific and run unchanged on the macOS Release leg and all four Linux legs. Applied BEFORE the
# shard split so the remaining gates rebalance; the count is printed so a log reader sees the omission
# instead of inferring it from a shorter gate total. A name in the file that matches no gate is an error:
# a stale exclusion silently excluding nothing is how a list like this rots.
excluded = []
if exclude_list:
    with open(os.path.join(root, exclude_list)) as fh:
        wanted = [ln.split("#", 1)[0].strip() for ln in fh]
    wanted = [w for w in wanted if w]
    unknown = [w for w in wanted if w not in gates and not (only and only not in w)]
    if unknown and not only:
        sys.exit(f"--exclude-list {exclude_list} names gates that do not exist: {' '.join(unknown)}")
    excluded = [g for g in gates if g in wanted]
    gates = [g for g in gates if g not in wanted]
    print(f"exclude-list {exclude_list}: {len(excluded)} gate(s) not run on this leg: {' '.join(excluded)}")

# --- ALONE RETRY: a red under load is re-asked once with the machine to itself (2026-11-19) ------------------------
# Under three parallel builders on one dev machine, most shard reds were not defects: of ~16 reds per train, 1-2 were
# real and the rest were TIMEOUTs or a handful of gates whose timing arms are known to flake under load, each rerun
# alone BY HAND (hours per train, and one ad-hoc loop clobbered its own loop variable). So the harness does it: after
# the parallel pass (and the exclusive one), every gate that hit its TIMEOUT, and every red gate NAMED in the one
# committed list below, is run once more, ALONE, serially, with the same budget. A gate that passes then is reported as
# PASS(alone-retry), counted in its own alone_retry= field, listed under ALONE-RETRY, and never folded into pass= --
# a reader can always tell "green" from "green only on a quiet machine". A red that is neither a TIMEOUT nor in the
# list is a real red and is NOT retried. Default ON for --shard runs (the CI legs and the trains' shard loops), OFF for
# whole-suite and --only runs; --alone-retry / --no-alone-retry override either way.
#
# ALONE_RETRY_MAX bounds the cost: when more gates qualify than that, the reds are not load -- a hung binary times out
# EVERY gate -- and a serial rerun of each at its full budget would be hours of nothing, so none is retried and the
# summary says so.
#
# THE LIST is .github/pargates-load-timing.txt, same shape as --exclude-list's files: one gate per line, `#` comments,
# each line saying which arm flakes and where it was seen. A name that matches no gate is an error, for the same reason.
ALONE_RETRY_MAX = 8
LOAD_TIMING_LIST = os.path.join(".github", "pargates-load-timing.txt")
if alone_retry is None:
    alone_retry = shard is not None


def _load_timing_gates():
    path = os.path.join(root, LOAD_TIMING_LIST)
    if not os.path.isfile(path):
        return set()
    with open(path) as fh:
        named = [ln.split("#", 1)[0].strip() for ln in fh]
    named = [n for n in named if n]
    unknown = [n for n in named if n not in all_gates]
    if unknown:
        sys.exit(f"{LOAD_TIMING_LIST} names gates that do not exist: {' '.join(unknown)}")
    return set(named)


load_timing_gates = _load_timing_gates() if alone_retry else set()

# --- longest-first (LPT) scheduling -----------------------------------------------------------
# A greedy scheduler minimizes wall time by handing the slowest jobs to workers FIRST -- a long
# gate started late is a long gate that ends up running solo after every worker finishes its
# short queue. We persist each gate's measured seconds across runs and sort by that next time.
#
# The timings file must NOT live under test/ (item 7 above already burned us once on a scanner
# that discovers anything in that directory and treats it as a gate) and must not need
# committing -- it's a per-machine measurement, not project state. tempfile.gettempdir() honors
# $TMPDIR first, same as the binary's own cacheDirLadder(), so this is the same convention the
# rest of the repo already uses for scratch state. Keyed by the repo root's absolute path (hashed,
# so worktrees/checkouts of the same repo at different paths don't collide or share a stale file).
def _root_key():
    return hashlib.sha1(root.encode("utf-8")).hexdigest()[:16]


def _timings_path():
    return os.path.join(tempfile.gettempdir(), f"ripwire-pargates-timings-{_root_key()}.json")


def _load_timings(path):
    # Corrupt/missing/foreign-shaped JSON must degrade to "no history" -- never crash the run.
    # A stale or hand-edited file is exactly the kind of thing that WILL show up in the wild.
    try:
        with open(path) as fh:
            data = json.load(fh)
        if isinstance(data, dict):
            return {g: dt for g, dt in data.items() if isinstance(dt, (int, float))}
    except (OSError, ValueError):
        pass
    return {}


prior_timings = _load_timings(_timings_path())

# --- sharding: one deterministic slice of the suite per CI job -------------------------------------
# CI runs this suite on every release leg; at 560+ gates that is ~150 CPU-minutes, i.e. ~60 min wall at
# -j 3 on a 4-vCPU runner, and the wall clock of the whole workflow IS one leg's suite. Splitting the
# list across N runner jobs divides that. The split has to be (a) deterministic -- every job computes
# the same partition from the same inputs, no shared state -- and (b) balanced by cost, or the shard
# that draws binoverridecheck + pagingsweepcheck + knownitemcheck finishes last and nothing was gained.
# So the weights come from a COMMITTED table (.github/pargates-shard-weights.json: median measured
# seconds per gate, regenerated from the local timings file when the suite's shape moves), not from
# the per-machine scratch timings above, and the assignment is longest-processing-time-first: gates
# sorted by weight descending (name ascending on ties), each handed to the currently lightest shard.
# A gate missing from the table gets the table's median -- unknown is not free, and it is not the
# slowest thing in the batch either when the question is which shard, not which worker. The scheduler
# below still orders the shard's own gates by the local scratch timings, exactly as before.
def _shard_weights():
    path = os.path.join(root, ".github", "pargates-shard-weights.json")
    w = _load_timings(path) if os.path.isfile(path) else {}
    if not w:
        return {}, 1.0
    med = sorted(w.values())[len(w) // 2]
    return w, med


# SHARD_APART (2026-11-26, lane GATE-SPLIT): groups of gates that must never share a shard. A weight says how long a
# gate takes ALONE; it cannot say that two gates slow EACH OTHER down. binoverridecheck (a meta-gate: ~870 gates
# re-run against a stub on 6 worker threads of its own) and mcpframehonestycheck (arm K: ~200 back-to-back MCP edit
# ingests) both ran at their 1200 s budget on macos-26 Release shard 2/4 -- 1,137.4 s and 1,106.2 s on #754's run,
# 1,207.8 s and 1,201.3 s (killed) on #756's -- while mcpframehonestycheck took under 262 s on the macos-26 plain leg,
# whose skip list drops binoverridecheck. Plain LPT put them together on every leg: binoverride is the 2nd-heaviest
# row, and mcpframe arrived 7th when shard 2 was the lightest. A gate in a group is handed the lightest shard that
# holds NO other member of its group; only when every shard already holds one (N smaller than the group) does it
# fall back to the lightest shard overall, and the plan says so (apart_unmet=). Correcting the weights instead would
# separate them only until the next regeneration; this holds for any weights. test/shardapartcheck.sh gates it.
SHARD_APART = (("binoverridecheck.sh", "mcpframehonestycheck.sh"),)


def shard_plan_for(gate_names, n):
    weights, median = _shard_weights()
    order = sorted(gate_names, key=lambda g: (-weights.get(g, median), g))
    buckets = [[] for _ in range(n)]
    load = [0.0] * n
    group_of = {g: k for k, grp in enumerate(SHARD_APART) for g in grp}
    held = [set() for _ in range(n)]     # the apart groups each shard already holds a member of
    unmet = 0
    for g in order:
        k = group_of.get(g)
        free = [j for j in range(n) if k is None or k not in held[j]]
        if not free:
            free, unmet = list(range(n)), unmet + 1
        i = min(free, key=lambda j: (load[j], j))
        buckets[i].append(g)
        load[i] += weights.get(g, median)
        if k is not None:
            held[i].add(k)
    return buckets, load, unmet


if shard_plan:
    n = shard[1] if shard else 4
    buckets, load, unmet = shard_plan_for(gates, n)
    for i, (b, w) in enumerate(zip(buckets, load), 1):
        print(f"shard {i}/{n}: {len(b)} gates, predicted {w:.0f}s")
        print("  gates: " + " ".join(sorted(b)))     # membership, so a gate (test/shardapartcheck.sh) can read the plan
    print(f"total {len(gates)} gates, predicted {sum(load):.0f}s; largest shard {max(load):.0f}s"
          + (f"; apart_unmet={unmet} (fewer shards than an apart group's members)" if unmet else ""))
    sys.exit(0)

if shard:
    buckets, load, unmet = shard_plan_for(gates, shard[1])
    gates = buckets[shard[0] - 1]
    print(f"shard {shard[0]}/{shard[1]}: {len(gates)} gates, predicted {load[shard[0] - 1]:.0f}s "
          f"(largest shard {max(load):.0f}s)"
          + (f"; apart_unmet={unmet} (fewer shards than an apart group's members)" if unmet else ""))

# Sort longest-first using recorded durations. A gate with NO recorded duration is unknown, not
# fast -- treat it as potentially the slowest thing in the batch (float('inf')) so it schedules
# EARLY, alongside the known-long gates, rather than drifting to the tail of the run where an
# unlucky first-time-seen slow gate would extend the wall clock the same way a genuinely-slow
# gate starting late would.
gates.sort(key=lambda g: -prior_timings.get(g, float("inf")))

# A wall-clock budget cannot be interpreted while five unrelated compiler/git-heavy gates are saturating
# the machine beside it. Keep the measured gate in this same authoritative run, but give its timing window
# exclusive ownership after the parallel correctness wave.
exclusive = {"editcheckcheck.sh"}

# --- per-gate budget overrides (W1-V4, 2026-08-11) ---------------------------------------------
# A flat cap is wrong for the minority of gates whose HONEST work exceeds it -- the fix is a per-gate
# override, not a raised global ceiling that would blunt the tripwire for the other ~370 gates that
# really do finish in seconds. This is a declared table (gate name -> budget seconds), not a marker
# line grepped out of each gate file: the table is the single place a reviewer checks "is this gate's
# timeout honest", and it can't drift out of sync with a comment buried in a script nobody re-reads.
#
# DEFAULT_TIMEOUT_SEC applies to every gate not named below.
#
# The six *importprecisecheck/*condcheck entries build a SECOND ripwire from git HEAD to diff today's
# resolver against it, sharing one sha-keyed binary through test/lib/headbinlib.sh: one elected
# builder, the rest wait on its lock. A full build is ~50s on the dev machine but several minutes on a
# 4-vCPU CI runner with -j 3 gates already competing for it, so DEFAULT_TIMEOUT_SEC is not a budget
# for them -- it is shorter than the work. Measured: rc=124 at 300.1 s on ALL FOUR Linux legs of CI run
# 31182301976, green on macOS where the same build fits in ~60 s. headbinlib.sh's own waiter budget
# must stay well under 900 -- its comment explains the coupling.
# Since 2026-09-10 CI no longer builds that binary inside any gate: ci.yml builds it in its own step BEFORE this
# harness starts and exports RIPWIRE_HEADBIN, and headbinlib's STAGED mode then never builds and never waits
# (test/headbinstagecheck.sh). No timeout could have fixed it -- the build is super-linear in the -j contention
# these budgets run under, so a slow draw outgrew 900 s and then 1200 s. The six numbers stay as declared because
# the unstaged path (a local run with RIPWIRE_HEADBIN unset) still builds inside the first gate and still waits.
#
# cppbenchcheck / regexbombcheck: legitimate ASan-on-a-cold-cache work, not a hang -- ~856 s and ~804 s
# measured respectively -- so the old flat 300 s cap read a healthy run as a timeout. 1200 s leaves
# headroom above both measurements without being so loose it stops meaning anything.
#
# binoverridecheck / estchargecheck / pagingsweepcheck (2026-08-23): the same story a third time, and the
# reds were counted as three separate mysteries before anyone lined them up. All three hit rc=124 at
# exactly 300.0-300.1 s on the ubuntu legs of CI run 32609218692 -- "exactly the budget" is the signature
# of a cap, not of a hang, and a real hang does not stop at the cap on four legs and finish in under a
# minute on the fifth. Measured on an idle dev machine against the same commit: 54 s, 26 s and 34 s wall.
# binoverridecheck is the heaviest because it is a META-gate -- it re-runs a slice of the suite against a
# sentinel binary, so it pays the suite's own cost while competing for the same -j 3 -- which is why it
# also overran on macos-14 Release where the other two fit. A 4-vCPU runner at -j 3 is roughly a 6-11x
# multiplier on these, putting the honest CI numbers well past 300 s and under 900 s; 900 matches what the
# six *importprecisecheck/*condcheck entries above already use for the same reason. Per the house rule
# that build and CI cost never gate on wall clock, a budget here is a hang tripwire, not a perf bar.
# --budget-scale (2026-09-07, first sharded CI runs): the flat default is a HANG tripwire calibrated on an idle
# dev machine, and a 4-vCPU runner at -j 3 is a 3-8x multiplier on any gate's wall time (mcpframehonestycheck
# 151 s local -> rc=124 at 300.1 s; paginationcheck 53 s local -> rc=124 at 300.0 s). Sixty-four uncapped gates
# sit inside that multiplier of the cap, so per-gate entries would be the wrong shape -- and raising the constant
# itself would blunt the tripwire on the machines it was measured on. So CI passes a scale factor that applies
# to the DEFAULT, and a declared entry below acts as a FLOOR under it rather than a ceiling over it. The
# TIMEOUT message names the effective budget and the scale, so a red still names its own limit.
#
# The floor (2026-09-10) repairs an inversion the first shape had. Skipping the scale for declared entries
# meant that under CI's --budget-scale 4 the gates this table calls out as HEAVY were the only gates in the
# job running on LESS time than an ordinary one: crossdirincludecheck, which builds a whole second ripwire
# from git HEAD, got 900 s while xmlwellformed -- which pipes one map through xmllint -- got 300 x 4 = 1200.
# Measured on a CI run of main (34479806177, macos-14 Release shard 2/2): crossdirincludecheck rc=124 at
# 900.1 s in a shard whose wall was 3588.6 s, with xmlwellformed at 585.8 s and rootrelcheck at 345.9 s in
# the same job -- every gate on that runner ran 6-10x its idle-local wall, and only the UNDECLARED ones had
# a budget that had moved with it. max(declared, default x scale) keeps each declared number meaningful on
# the machine it was measured on (at scale 1.0 the declared value still wins, unchanged) and stops the table
# from buying a gate less time than saying nothing would have. It never loosens a tripwire below today.
DEFAULT_TIMEOUT_SEC = 300
GATE_BUDGET_SEC = {
    "crossdirincludecheck.sh":    900,
    "warmpeakcheck.sh":           600,   # five ~10 s indexes of a generated 1,200-file tree (two cold, two warm, --no-cache) under /usr/bin/time
    "nestedimportcheck.sh":       900,
    "preproccondcheck.sh":        900,
    "pyimportprecisecheck.sh":    900,
    "pymodulealiascheck.sh":      900,   # same shape as pyimportprecisecheck.sh: headbinlib builds a HEAD binary
    "rustimportprecisecheck.sh":  900,
    "tsimportprecisecheck.sh":    900,
    "bodydialectcheck.sh":        900,   # T3 gave --for/--pack-task real body assembly (v0.3.5/6);
                                         # ~160 s CPU -- a plain -O0 CI runner overruns the flat cap
                                         # while a healthy local run takes ~17 s wall.
    "binoverridecheck.sh":        2000,  # meta-gate: re-runs a suite slice against a sentinel binary,
                                         # so it pays the suite's cost while competing for the same -j.
                                         # ~54 s idle local; rc=124 at the flat cap on 5 of 6 CI legs.
                                         # 2026-12-31: 900 -> 2000. da9bc5443 (12-10) cut its default pool from
                                         # 6 workers to 2 (BINOVERRIDE_JOBS) after a 16 GB dev machine ran out of
                                         # memory; the 900 predates that. Measured alone at 2 workers on an M-series
                                         # Mac: 983 s wall, rc=0, so every local pargates run hit rc=124 at 900 s.
                                         # CI's 6-worker pool is unchanged; its scale-4 legs now get 2000 s instead
                                         # of 1200 s (scale 8 stays at 2400 s). 2000 is ~2x that run.
    "estchargecheck.sh":          900,   # ~26 s idle local; rc=124 at the flat cap on all ubuntu legs.
    "pagingsweepcheck.sh":        2400,  # ~34 s idle local; rc=124 at the flat cap on all ubuntu legs. 2026-10-09 (train 26c):
                                         # under CI's --budget-scale 4 the 900 here lost to the 1200 s scaled default, and the
                                         # gate measured 786.5 s on the 26b macOS-plain leg, 1086 s on a trial with PR #362, and
                                         # rc=124 at exactly 1200 s on 26b's first run (re-run to pass). The hang tripwire now
                                         # sits at 2x the slowest measured run; the pagination sweep itself is the next lane's
                                         # candidate for a split into its own gate.
    "slicediffcheck.sh":          900,   # replays 57 labelled commits (checkout + --slice --since each); ~80 s local
    "mcpframehonestycheck.sh":    900,   # 2026-09-07 (first sharded CI run 34145918269): rc=124 at 300.1 s on three of
                                         # four Linux legs' shard 2 -- "exactly the cap" again. ~150 s local; a shard
                                         # job hands it fewer neighbours to hide behind than the whole suite did.
    "mcpreloadasancheck.sh":      1800,  # one long-lived sanitizer MCP session, 20 cycles, every answer checked against a one-shot CLI run
                                         # (a few hundred of them); its own wall-clock cap is 1500 s (RIPWIRE_GATE_SESSION_CAP_SEC), this is
                                         # the hang tripwire above it. Idle local wall time is in the lane report, not here.
    "knownitemcheck.sh":          900,   # 2026-09-05: --eval-retrieval stopped sampling 150 symbols in PATH order and
                                         # now grades its whole population exhaustively (the sampler measured the corpus,
                                         # not the ranker -- docs/EVALS.md section 7). The gate runs it twice on src/ for
                                         # the determinism arm plus three bounded corpora for the order-independence arm:
                                         # ~132 s idle local, where it was ~10 s. Under the flat cap this is the same
                                         # rc=124-at-300.0 s signature the three gates above carry, and the two entries
                                         # directly above are 26 s and 34 s local -- a 4-vCPU leg running -j 3 has no
                                         # chance of fitting 132 s. Per the header: a budget here is a HANG TRIPWIRE,
                                         # not a perf bar; the eval is deliberately exhaustive and its cost is the price
                                         # of a number that no longer moves with a file's path.
    # 2026-09-05 (capture-audit round landed, CI run 33978240573): three universe-sweep gates from that round hit
    # rc=124 at exactly 300.0-300.1 s -- the cap signature again, not a hang. compactlegendcheck overran on ALL
    # FIVE failing legs (it runs the compact legend rewrite over every XML verb, full and compact, plus the MCP
    # twins), shapingflagcheck on the four ubuntu legs (every kShapingVerbs row probed on a shape where the budget
    # binds, un-budgeted and budgeted), collectioncapcheck on macos-14 Release only (15 s idle local -- it lost
    # the CPU to the two above at -j 3, the pagingsweepcheck story). Measured on the dev machine with the three
    # running concurrently: 107 s, 166 s, 15 s wall. At the runner's 6-11x, the first two land past 900, so they
    # take the 1200 that cppbenchcheck/regexbombcheck already use; collectioncapcheck takes 900 like pagingsweep.
    # Making the two sweeps cheaper (one ingest shared across probes) is registered for the terminality round's
    # battery-hygiene lane; a budget here is the hang tripwire, never the perf bar.
    #
    # 2026-09-05, LATER (terminality round A, lane V2): that registered work LANDED, and these two rows come
    # DOWN 1200 -> 900. Both gates now redirect $TMPDIR into their own scratch dir and warm each root they
    # probe ONCE, instead of passing --no-cache on every probe; the private TMPDIR is what makes a warm probe
    # safe beside a parallel battery, because both gates assert byte-identity between two runs of the same
    # argv and a sibling gate's blob write would otherwise move a cache-reporting row (--doctor's cache-dir
    # bytes=) between them. Identical arm sets before and after, ALL PASS both ways.
    #
    # THE ARITHMETIC, measured the same way the paragraph above measured it -- the three gates running
    # concurrently on the dev machine, before and after, same machine, same binary:
    #     compactlegendcheck  74.1 s -> 53.9 s   (-27%)      solo: 68.6 s -> 49.4 s
    #     shapingflagcheck   107.2 s -> 71.1 s   (-34%)      solo: 105.6 s -> 66.5 s
    #     collectioncapcheck   8.8 s ->  9.6 s   (untouched; the noise band on this measurement)
    # Scaling the budget by the measured ratio: 1200 x 53.9/74.1 = 873 and 1200 x 71.1/107.2 = 796 -- both
    # land on the 900 tier pagingsweep/collectioncap already use. Cross-checked against the runner factor
    # this file's own rows are derived from: at 6-11x, 53.9 s projects to 323-593 s and 71.1 s to 427-782 s,
    # so 900 still clears the SLOWEST projection with headroom, which is the property a hang tripwire needs.
    # NOT taken: 4x the local wall (216 s / 284 s). That is below the flat 300 s default and would re-create
    # exactly the rc=124 reds these rows were added to fix -- these gates got ~30% cheaper, not 4x cheaper,
    # and a budget has to survive the slowest leg, not the machine it was measured on.
    # WHERE THE REST OF THE TIME IS, so the next lane does not re-run this experiment: profiled with a
    # timing shim, shapingflagcheck makes 890 binary invocations totalling well under a third of its wall.
    # The binary is no longer the dominant cost of either gate -- the residual is the per-row shell/awk/
    # python glue of the universe sweeps. Another round of ingest-sharing buys nothing; only fewer
    # subprocesses per row would.
    #
    # 2026-09-05, LATER STILL (terminality round A wave-2 verifier, N1; lane V3): shapingflagcheck goes back
    # UP to 1200 and compactlegendcheck STAYS at 900. Nothing about the gates changed -- the BASIS did. V2
    # measured the pair with only their two siblings running; the verifier re-timed them at the same commit
    # under a full parallel battery (load average 19), which is the contention shape a CI leg at -j actually
    # has and closer to it than a three-gates-only run. Both ALL PASS; the walls are higher:
    #     gate                V2 concurrent   V2 solo   verifier, LOADED   x6      x11     budget   margin
    #     compactlegendcheck        53.9 s     49.4 s          69 s       414 s   759 s     900     141 s
    #     shapingflagcheck          71.1 s     66.5 s          80 s       480 s   880 s     900      20 s
    # At the 6-11x runner factor THIS FILE's own rows are derived from (see the header paragraph),
    # compactlegendcheck projects to 759 s at the top of the range and clears 900 by 16%; shapingflagcheck
    # projects to 880 s and clears it by 20 s, which is 2.2% -- less headroom than the round's own
    # measurement noise, on the gate CI run 33978240573 went red on across four ubuntu legs. A budget here is
    # a hang tripwire, never a perf bar (the house rule that build and CI cost never gate on wall clock), so
    # the two errors are not symmetric: a too-generous budget costs nothing at all, and a thin one costs a
    # red CI leg and the hour spent re-deciding whether it was a hang. 1200 is the tier
    # cppbenchcheck/regexbombcheck already use for exactly this reason. compactlegendcheck's 141 s is real
    # headroom and is left alone -- the row that needs the margin is the one that gets it.
    # 2026-10-27 (CI-FLAKES FIX1): 900 -> 1800. PR #444 run 40431017609 (macOS plain shard 1/4) was killed at 1200.8 s (900 declared,
    # scaled to 1200 by the harness) with every arm up to the kill PASS (the kill landed in the (UD) arm's dialectpin.py, which is
    # NOT slow: the arm took 62 s of 2115 s below); the same job passed in 871.8 s on run 40417160699. So the wall is the runner's
    # contention, not one arm. Measured here, build/ripwire plain, per-arm timestamps, host load average 12-13 on 10 cores with
    # five other lanes' gates running: 2115 s total ((A) 7-52 s, (A-PIN) 25 s, (R) 25 s, (U) 758 s, (F) 29 s, (P) 384 s,
    # (L) 56 s, (M) 17 s, (N) 201 s, (D) 487 s, (UD) 62 s, (UW) 13 s), against 50-70 s on an idle host: a 30-40x swing for the
    # same gate. No arm dominates (the largest, (U), is 36 %), so splitting one out would not move the total; the budget is a hang
    # tripwire, never a perf bar, and 1800 clears the observed CI kill by 1.5x.
    # 2026-10-27 (CR harvest of PR #457, 4392937909): 1800 -> 3600. Two COMPLETED runs on a loaded host outlast 1800: the 2115 s one
    # above and a standalone 3072 s run on the train branch (344 PASS / 0 FAIL, host load 12-16). A budget under a measured completed run
    # reads contention as a hang, and this table's rule is that a generous tripwire costs nothing. 3600 clears 3072 by 17 % (and the
    # observed CI kill at 1200 by 3x); a real hang still dies, an hour on.
    "compactlegendcheck.sh":     3600,
    "shapingflagcheck.sh":       1200,
    "collectioncapcheck.sh":      900,
                                          # under -j6, rc=124 at the flat cap on both ubuntu PLAIN legs of run
                                          # 33762934972 (Release legs and macOS fit). Warm replay landed with this row.
    # 2026-10-27 (CI-FLAKES-2): 1200 -> 2400. Killed at exactly 1200 s on macOS plain shard 4/4 three times (10-13 #394, 10-23
    # #434, 10-27 train-39 run 40474282856 attempt 1); green on the retry at 640 s, and ~856 s is the worst green in the comment
    # above. The 10-27 runner was ~1.5x slower on EVERY gate (paginationcheck 297 -> 466 s, shapingflagcheck 282 -> 453 s), so the
    # honest slow-draw figure is worst green 856 s x 1.5 = ~1285 s, ALREADY past the 1200 that killed it; a kill proves only
    # "> 1200", so the budget takes 2x that floor. The gate itself got ~17 % cheaper in the same change (69 -> 57 ripwire calls: the
    # lock-restoring re-mine no longer re-scores every arm; test/cppbenchcheck.sh header), which is margin, not the basis. Local
    # (plain, loaded host, load 8-12): 423 s before, 407 s after with 17 % fewer calls at a 14 % higher per-call mean (load, not
    # code). A budget here is a hang tripwire, never a perf bar.
    "cppbenchcheck.sh":          2400,
    "regexbombcheck.sh":         1200,
    # 2026-11-14 (lane qd-rename-identity): qdrenameidentitycheck runs ~25 --quality-delta/--clones/--metrics calls over five
    # languages' git repos (five per language). Each call on a two-file repo is ~0.3 s CPU but 2-6 s wall on a loaded host (git
    # spawns, the HEAD-baseline archive); the first 9-call-per-language draft took 455 s solo and hit the 300 s cap under -j 3.
    # A budget here is a hang tripwire, never a perf bar.
    "qdrenameidentitycheck.sh":   900,
    # 2026-11-14 (lane qd-git-rename-heal): the same shape, six calls per language (a --clones premise and five --quality-delta).
    "qdgitrenamehealcheck.sh":    900,
    # 2026-12-27 (lane lwfix): lookupwidencheck passed --no-cache on all 82 calls, so each of its 38 calls on the repo root
    # cold-indexed ~6,000 files: 188 s idle local (PASS 101/0), 620-1140 s on CI, rc=124 at the 1200 s scaled default on plain
    # legs (main's schedule red 12-25 and 12-26). It now indexes each (binary, repo) pair once into a private RIPWIRE_CACHE_DIR
    # and checks warm == --no-cache on three calls (its (C) arm): 60-77 s idle local, five runs. 240 is ~3x that. It sits under
    # DEFAULT_TIMEOUT_SEC, so the floor rule leaves the effective budget at 300 s locally and 1200 s under CI's --budget-scale 4;
    # the row records the measured basis, so a later slowdown past it reads as news rather than as the old normal.
    "lookupwidencheck.sh":        240,
}
parallel_gates = [g for g in gates if g not in exclusive]
exclusive_gates = [g for g in gates if g in exclusive]


# --- a failing gate's output: kept whole, and summarised by the line that FAILED ------------------
# (F1/F2, terminality round A 2026-09-05.) The summary used to print a failing gate's last 12 non-blank
# lines out of a 2500-char tail, which is the wrong 12 lines for the way this repo's gates are written:
# a gate prints `  FAIL  arm (X) ...` at the moment the arm fails and then keeps going through its
# remaining arms, so the tail is a wall of PASS rows and a closing `SOME CHECKS FAILED`. That is
# literally what three rounds of readers saw -- V1 ("eleven PASS lines then SOME FAILED"), V2 and the
# capture-audit close all recorded the same loss, each time for `gitstampcheck`, and each time the arm
# that failed stayed unknown. Printing FEWER trailing lines would not have helped; the fix is to select
# the failure-carrying lines, not to move the window.
#
# Three changes, all in service of "a red names what failed":
#   1. stdout and stderr are captured MERGED, in the order the gate wrote them (stderr=STDOUT), instead
#      of concatenated after the fact -- a message written to stderr next to the FAIL row it explains
#      no longer teleports to the end of the transcript.
#   2. A failing gate's FULL output is written to FAIL_LOG_DIR/<gate>.log and the path is printed. The
#      summary is a summary; nothing is destroyed by it any more.
#   3. The summary prints, in this order: the failure-shaped lines with their line numbers, then the
#      LAST 5 lines of the transcript. Failure shapes are the repo's own markers first, anchored and
#      case-sensitive (`  FAIL  `, `FAILURES ABOVE`, `SOME CHECKS FAILED`, `TIMEOUT after`) exactly as
#      regression.sh's absorb window does it, so a PASS row whose prose contains the word "fail" cannot
#      hijack the selection; only if a gate produced none of those (it died before its own reporting)
#      do the loose shapes -- `error:`, `fatal`, `Sanitizer`, a Python traceback, a missing binary --
#      get a turn.
REPORT_CHARS = 2000     # the stored report for a skipped gate -- see skip_report(), which keeps the declaration
FAIL_TAIL_LINES = 5
FAIL_MARK_LINES = 10
# re.M because classify_skipped() matches this against a WHOLE transcript: without it `^` binds only to the start
# of the string, every anchored alternative here is dead below line 1, and the only one that would still fire is the
# unanchored "SOME CHECKS FAILED" -- so a gate that printed a FAIL row and then a SKIP row read as "proved nothing".
# A no-op for failure_lines(), which searches one line at a time: a single line has no newline for `^` to find.
_MARKER_RE = re.compile(r"^\s*FAIL\b|^FAILURES ABOVE|SOME CHECKS FAILED|^\s*TIMEOUT after", re.M)
_LOOSE_RE = re.compile(r"error:|fatal|Sanitizer|Traceback|command not found|no ripwire binary|required$")


def _fail_log_dir():
    return os.path.join(tempfile.gettempdir(), f"ripwire-pargates-fails-{_root_key()}")


def failure_lines(out):
    """The lines a reader needs: the markers this repo's gates print when an arm fails."""
    lines = out.splitlines()
    marked = [(i + 1, ln) for i, ln in enumerate(lines) if ln.strip() and _MARKER_RE.search(ln)]
    if not marked:
        marked = [(i + 1, ln) for i, ln in enumerate(lines) if ln.strip() and _LOOSE_RE.search(ln)]
    return marked


def failure_report(out, logpath):
    """The block printed under FAILURES for one gate: what failed, then how it ended, then where the
    whole thing is. Composed here so the run's result rows stay small -- only this summary is carried
    back from the worker, never every gate's full transcript."""
    lines = out.splitlines()
    total = len(lines)
    marked = failure_lines(out)
    block = []
    if marked:
        block.append(f"what failed ({len(marked)} failure-shaped line(s)):")
        for lineno, ln in marked[:FAIL_MARK_LINES]:
            block.append(f"  L{lineno}: {ln}")
        if len(marked) > FAIL_MARK_LINES:
            block.append(f"  ... {len(marked) - FAIL_MARK_LINES} more — see the full log")
    else:
        block.append("what failed: no failure-shaped line in the transcript (the gate died before its own reporting)")
    tail = [(i + 1, ln) for i, ln in enumerate(lines) if ln.strip()][-FAIL_TAIL_LINES:]
    block.append(f"last {len(tail)} line(s) of {total}:")
    for lineno, ln in tail:
        block.append(f"  L{lineno}: {ln}")
    block.append(f"full output: {logpath}")
    return "\n".join(block)


# --- SKIPPED vs PASSED: a gate's FIRST verdict decides (2026-09-13) ----------------------------------------------
# A gate that SKIPS is not a gate that PASSED. argvdiffcheck skips without a RIPWIRE_BASE reference binary, and
# reporting that as a pass is exactly the green-while-inert failure this suite exists to catch elsewhere (the
# CI/NDEBUG blindness is the same family).
#
# This used to read `"SKIP" in out[:400]` -- a ruler laid over the transcript, and the transcript's origin moves.
# The ruler was 400 CHARACTERS, not bytes: run_gate hands back raw bytes, run() decodes them
# (`out = raw.decode("utf-8", "replace")`) and the slice lands on the str, so it counted code points. This
# suite prints box-drawing rules and em dashes liberally, so an offset quoted in bytes against that threshold
# is a unit error -- which is why every offset below names its unit.
# Gates open with a banner naming their own absolute paths (`<name>: BIN=<abs>  ROOT=<abs>`) -- 515 of the 628
# transcripts in one full run carry the crawl root in their first line -- so for those the window's CONTENTS are a
# function of the checkout's pathname. Measured on w3fixlegendcheck, whose output is byte-identical after line 1:
# the banner is 217 B from an 87-char root and 67 B from a 12-char one, and every offset after it moves by that
# 150 B -- about 2 B per character of path, because the root is spelled twice.
#
# REPRODUCED, and the tree matters. The reported symptom was `skip=2` from a 137-char checkout against `skip=3`
# from a 38-char one on 3c191bdf -- a commit on lane/recent-scope, NOT on main. On that tree w3fixlegendcheck's
# N=3 partition arm TIES (`TIE 0.0928 vs 0.093`) and honestly skips, and that tie row is the third thing the gate
# prints. Running that tree's gate from two checkouts, same binary, arm output byte-identical after line 1:
#     38-char root    banner 168 B    tie row starts at 308    -> old rule: SKIP
#    138-char root    banner 268 B    tie row starts at 408    -> old rule: PASS
# It straddles the window by 8 bytes. On main (c1915d21) that arm does NOT tie -- N=3 passes -- so its only skip
# marker is the NDEBUG degrade row about 3 KB in, and the symptom does not reproduce there at any path length.
# An absolute offset in this comment is therefore a property of a named tree, never a constant of the gate.
# `skip=` is read before every push; a count that moves with the pathname is not evidence.
#
# AND THE EXPOSURE IS NOT ONE GATE'S. Measured over all 628 transcripts of one full run: 24 gates print a skip
# MARKER downstream of at least one absolute-root mention (28 by the bare substring the old rule actually looked
# for, the extra four being gates that only narrate the word), so their classification moves with the checkout. The
# nearest is a REAL standing skip -- editchecknotecheck declares its skip at byte 145, and 255 more characters of
# checkout path (a 342-char root: ordinary for a nested worktree or a CI runner) push that declaration out of the
# window, at which point the suite reports a gate that proved nothing as a PASS. Which gates are in range is a
# property of the MACHINE, not of the commit, so the answer is not a wider window.
#
# THE RULE: a gate that proves nothing says so BEFORE it claims anything. The FIRST verdict marker in the
# transcript decides -- a SKIP ahead of every PASS and FAIL marker is a WHOLE-GATE skip ("ran, but proved
# nothing"); a SKIP that follows one is an ARM-level skip inside a gate that did prove something, and the gate is
# a pass. That is what this tree already did on purpose -- namingcalibrationcheck runs its live arm FIRST so that
# its skip banner precedes the instrument arm's pass rows, argvdiffcheck's skip is its opening line -- now written
# down and free of the offsets. (That gate's comment used to justify the order by byte offset; this same change
# rewrote it, so there is no longer a sentence there to quote.) Measured over one full run's 628 transcripts, the new rule and the old one
# disagree on ZERO gates: it reproduces today's answers on this tree and stops needing the pathname to do it.
#
# MARKERS, NOT SUBSTRINGS. Five gates NARRATE the word SKIPPED (doctorcheck, formatgatecheck, headbinstagecheck,
# mcpreadloopcheck, releaseinstallcheck) and prove plenty, so a verdict must be a row this tree's helpers actually
# print -- `  SKIP  x` from skip(), `<name>: SKIP ...`, `SKIP: ...`, `...; SKIP` -- never a bare mention of the
# word. The nearest gate-side contract is test/gateexitcheck.sh arm (D), but it holds LESS than the rule above: it
# flags an `exit 0` only where both a skip word and "ALL PASS" appear within three lines of it, so it does not
# police marker ORDER at all. This harness side is pinned by test/skipclassifycheck.sh.
#
# THE DIRECTION THIS RULE OPENS, disclosed rather than discovered later. A WHOLE-GATE skip that prints any PASS row
# BEFORE its skip marker is now counted as a PASS -- it looks exactly like a gate that proved something and then
# skipped an arm, and no transcript can tell the two apart. No gate in the suite does this today (the 628-transcript
# replay is the evidence) and the convention "announce the skip before you claim anything" is what the two
# sanctioned skips already follow, but NOTHING ENFORCES IT: a gate that grew a `  PASS  fixture present` row above
# its skip banner would go from skip to pass silently. That is the green-while-inert direction this count exists to
# refuse, so it is stated here as an unenforced convention and is the obvious next arm for gateexitcheck.
_SKIP_RE = re.compile(r"^[ \t]*SKIP\b|^\S+:[ \t]*SKIP\b|;[ \t]*SKIP[ \t]*$", re.M)
# The `<name>: PASS` form is real: 15 gates print it, w3fixlegendcheck among them. Widening to it changes 0 of the
# 628 (no gate that prints it also prints a skip marker), so this is a latent hole closed, not a behaviour change.
_PASS_RE = re.compile(r"^[ \t]*PASS\b|^[ \t]*ALL PASS\b|^\S+:[ \t]*(?:ALL )?PASS\b", re.M)


def classify_skipped(rc, out):
    """True when the gate RAN BUT PROVED NOTHING: it exited 0, and the FIRST verdict marker in its output is a
    SKIP. A SKIP marker that follows a PASS or FAIL marker is an arm-level skip inside a gate that proved
    something, and is not counted. A function of the verdicts alone -- the same output is classified the same way
    from every checkout, whatever its pathname costs the transcript in leading bytes."""
    if rc != 0:
        return False            # a red is a FAILURE however it narrated itself: rc outranks every marker
    skip = _SKIP_RE.search(out)
    if skip is None:
        return False
    claims = [m.start() for m in (_PASS_RE.search(out), _MARKER_RE.search(out)) if m is not None]
    return all(skip.start() < c for c in claims)


# --- an NDEBUG skip from a build that does not define NDEBUG is a FAILURE (2026-09-16) --------------------------
# DISCLOSE is compiled out only where NDEBUG is defined, and CMake defines NDEBUG for exactly the build
# types `--version` names Release / RelWithDebInfo / MinSizeRel. On any other flavour (the plain `dev` configure, an
# ASan tree) a gate that skips an alert arm "because alerts are compiled out" asserted nothing AND gave a false
# reason, and the classification above cannot see it: an arm-level skip inside a gate that passed is a pass.
#
# The red this was written from: churnjoincheck G2, preproccondcheck's depth-bound arm and w3fixlegendcheck arm 6
# each decided the flavour by probing `--rank-by=churn --since=notadate` for an alert. e7688981 (M8) made that
# value a refusal that exits 1 before any degrade path runs, so from that commit (2026-09-04) all three printed their
# NDEBUG skip on the plain build too -- the leg CI keeps precisely to prove degrade paths (CONTRIBUTING.md §5) --
# with the suite green. So the harness reads the build type ONCE and fails any gate whose skip marker blames NDEBUG or compiled-out
# alerts on a flavour that compiles them in. It reads the gate's own skip rows (_SKIP_RE, never narration), so a
# skip for any other reason is untouched; a binary that names no build type DISARMS the check and the summary says
# so -- it never guesses a flavour in either direction. test/skipclassifycheck.sh arm (I) pins it both ways.
NDEBUG_BUILD_TYPES = ("Release", "RelWithDebInfo", "MinSizeRel")
_NDEBUG_REASON_RE = re.compile(r"NDEBUG|compiled out", re.I)


def build_type_of(path):
    """The build type `<binary> --version` names -- "dev" from `ripwire 0.6.1 (dev, AppleClang ...)`, the reading
    the gates share (`sed -nE 's/^[^(]*\\(([^,)]*).*/\\1/p'`) -- or None when the binary cannot run or names none."""
    try:
        p = subprocess.run([path, "--version"], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, timeout=60)
    except (OSError, subprocess.SubprocessError):
        return None
    m = re.match(r"[^(\n]*\(([^,)\n]*)", p.stdout.decode("utf-8", "replace"))
    if m is None or not m.group(1):
        return None
    return m.group(1)


def ndebug_skip_rows(out):
    """Every skip MARKER row in the transcript whose reason is NDEBUG / compiled-out alerts."""
    return [ln.strip() for ln in out.splitlines() if _SKIP_RE.search(ln) and _NDEBUG_REASON_RE.search(ln)]


def fail_ndebug_skips(rc, out):
    """(rc, out) with every NDEBUG skip row turned into a failure, when the binary under test names a build type that
    does not define NDEBUG; unchanged otherwise, including when no build type could be read. One FAIL row per
    offending skip, so each lands under "what failed" carrying its own build type."""
    rows = ndebug_skip_rows(out) if polices_ndebug_skips else []
    for row in rows:
        out += (f"\n  FAIL  pargates: skipped as if NDEBUG, on build type '{bin_build_type}', which does not define it "
                f"(DISCLOSE is compiled IN, so this arm asserted nothing): {row}")
    return (rc or 1) if rows else rc, out


def skip_reason(out):
    """The gate's own skip declaration, for the SKIPPED section -- the marker line itself, never a line that
    merely mentions the word."""
    return next((ln.strip() for ln in out.splitlines() if _SKIP_RE.search(ln)), "")


def skip_report(out, limit=REPORT_CHARS):
    """The report stored for a skipped gate: a bounded prefix of the transcript that is GUARANTEED to carry
    the gate's own declaration. classify_skipped() reads the WHOLE transcript, so a declaration sitting past
    `limit` would leave the SKIPPED section printing that gate with an EMPTY reason -- the one thing the
    section exists to say. Carrying the declaration costs one line, never the transcript, and a gate whose
    reason already falls inside the prefix gets a byte-identical report. Pinned by arm (H) of
    test/skipclassifycheck.sh, whose probe declares at character 3221."""
    head = out[:limit]
    decl = skip_reason(out)
    if decl and skip_reason(head) != decl:
        return decl + "\n" + head
    return head


# --- a gate is its whole process group, and a stop signals all of it (2026-09-10) ---------------------------------
# A gate's work runs in its children -- ripwire over whole trees, and on the unstaged path headbinlib.sh's parallel
# `cmake --build`. The budget used to be subprocess.run(timeout=), which expires into Popen.kill(): SIGKILL to the
# gate's bash and to nothing else, and SIGKILL runs no trap. Measured on a probe gate under a 2 s budget: its
# background child and the child it waited on inside $( ) were both alive, reparented to pid 1, after this harness had
# printed TIMEOUT -- still running beside the next gates, on runners the budget table above describes as super-linear
# in exactly that contention.
#
# So every gate starts in a session of its own, which makes it the leader of a process group holding each descendant
# that does not move itself out (one that calls setsid is out of reach), and a stop signals that group: TERM first, so
# the gate's EXIT trap still removes its temp dir -- a private checkout there is a whole tree of the repository -- then
# KILL for whatever is still in the group KILL_GRACE_SEC later. The grace belongs to the whole group, not to the gate's
# bash: a child whose output goes elsewhere can still be cleaning up after both are gone, and the first version KILLed
# it right then (CodeRabbit on #129). A group seen empty is never signalled again. What the gate printed before and
# during the stop is kept -- it is in the capture file described below, not in flight down a pipe.
#
# A session of its own also takes the gate out of the terminal's foreground group, so Ctrl-C would no longer reach it at
# all. pargates therefore catches SIGINT, SIGTERM and SIGHUP -- unless it inherited one ignored -- stops every running
# gate the same way within STOP_POLL_SEC, starts none after, and exits 128+signal with no summary. A gate admitted in
# the instant the signal lands, between run()'s check and its spawn, is stopped before its first read (CodeRabbit on
# #129); no check can close that window itself against an asynchronous signal. A second signal changes nothing: the
# stop is bounded by 2 x (STOP_POLL_SEC + KILL_GRACE_SEC). A SIGKILL to pargates itself reaches no gate.
# test/pargatescheck.sh runs these paths on probe gates, beside mutants of each that must go red.
KILL_GRACE_SEC = 10
STOP_POLL_SEC = 0.5
stop_signal = None      # the first SIGINT/SIGTERM/SIGHUP pargates received; set only by _on_stop_signal


def _on_stop_signal(signum, _frame):
    global stop_signal
    if stop_signal is None:
        stop_signal = signum
        try:
            # os.write, not print: a handler writing through sys.stderr can re-enter the write it interrupted
            os.write(2, f"\npargates: {signal.Signals(signum).name} -- stopping every running gate's process group\n".encode())
        except OSError:
            pass


for _sig in (signal.SIGINT, signal.SIGTERM, signal.SIGHUP):
    if signal.getsignal(_sig) is not signal.SIG_IGN:        # nohup, or `&` without job control: an inherited ignore stands
        signal.signal(_sig, _on_stop_signal)


def _group_alive(p):
    """Whether the gate's process group still has a member. An exited leader is reaped first, so it does not count."""
    p.poll()
    try:
        os.killpg(p.pid, 0)
    except ProcessLookupError:
        return False
    except OSError:
        pass                        # EPERM: a member exists that this process may not signal
    return True


# --- a gate's stdout is a FILE, never a pipe (2026-09-11) -------------------------------------------------------
# Whether a gate's `printf` succeeds is a property of what this harness hands it as stdout, and a verdict must never
# depend on it. stdout used to be subprocess.PIPE: a blocking pipe with a ~16 KiB kernel buffer, drained by one Python
# thread per gate. Let that reader stall -- GIL contention at -j 6, or the macOS runner starvation this repo has hit
# before -- and a verbose gate fills the buffer, its next printf BLOCKS inside write(2), and because bash installs its
# SIGCHLD handler without SA_RESTART (and every gate forks), the blocked write comes back EINTR. bash's printf then
# reports `write error: Interrupted system call` and returns non-zero, which is how PR #126 got
#     FAIL  B4 crossing: packet lists 12 of the map's 25 symbols in wide.md (cap 12)
# out of an arm whose pass condition (12 == 12, 25 > 12) held. Measured on a plain blocking pipe with a stalled
# reader: 600 arms -> 600 PASS lines AND 21 spurious FAILs, `Interrupted system call` on all 21. Contention alone did
# not do it (1500 arms drained a byte at a time: none), so it is the BLOCKED write specifically.
#
# A regular file cannot block a write, so the write cannot be interrupted, and there is no reader whose absence can
# break the descriptor -- the whole errno family goes away for every gate at once, however verbose and whatever the
# runner is doing. stderr stays stderr=STDOUT, i.e. the SAME open file description, so the two streams still interleave
# in real write order and a gate's stderr still lands beside the FAIL row it explains. The gate side of this is
# test/gateexitcheck.sh arm (G); this side is pinned by test/pargatescheck.sh arm (H). Note that test/regression.sh
# runs gates straight into CI's own pipe, where none of this applies -- which is why the gate-side contract, not this,
# is the load-bearing fix.
def _wait_for(p, secs):
    """Wait up to `secs` for the gate's leader -> True once it has exited and been reaped."""
    try:
        p.wait(timeout=secs)
        return True
    except subprocess.TimeoutExpired:
        return False


def _await_group(p, secs):
    """Wait until the gate's process group is empty or `secs` pass."""
    end = time.monotonic() + secs
    while _group_alive(p) and time.monotonic() < end:
        left = max(0.0, min(STOP_POLL_SEC, end - time.monotonic()))
        if _wait_for(p, left):
            time.sleep(left)        # the leader is reaped: what is left to wait on is the group itself


def _stop_group(p):
    """TERM the gate's process group and give the WHOLE group KILL_GRACE_SEC to exit -- not only its bash -- then KILL
    whatever is still in it and give that the same. A group seen empty is not signalled again. Nothing the gate wrote
    is at risk here any more: it is already in the capture file, including what the last members wrote on their way
    out. A descendant that left the group can still be writing after this returns; the caller reads the file once,
    so that tail is missed, exactly as the pipe version missed it."""
    for sig in (signal.SIGTERM, signal.SIGKILL):
        if not _group_alive(p):
            break
        try:
            os.killpg(p.pid, sig)
        except OSError:
            pass
        _await_group(p, KILL_GRACE_SEC)
    _wait_for(p, STOP_POLL_SEC)


def _capture_read(path):
    """Everything the gate and its descendants have written so far. A capture that cannot be read is empty, never a
    crash of the harness: the rc and the budget message still stand on their own."""
    try:
        with open(path, "rb") as fh:
            return fh.read()
    except OSError:
        return b""


def run_gate(argv, env, limit):
    """Run one gate in a session of its own, stdout and stderr merged in write order into a regular file. Returns
    (rc, output bytes, how): how is "exited", "timeout" (rc 124, its group stopped at the budget) or "stopped"
    (pargates itself was signalled)."""
    deadline = time.monotonic() + limit
    fd, capture = tempfile.mkstemp(prefix="ripwire-pargates-capture-", suffix=".out")
    os.close(fd)
    try:
        with open(capture, "wb") as fh, \
             subprocess.Popen(argv, cwd=root, env=env, stdout=fh, stderr=subprocess.STDOUT,
                              start_new_session=True) as p:
            while True:
                if stop_signal is not None:     # before every wait, the first included: a gate admitted as the signal landed stops now
                    _stop_group(p)
                    return 128 + stop_signal, _capture_read(capture), "stopped"
                if _wait_for(p, max(0.0, min(STOP_POLL_SEC, deadline - time.monotonic()))):
                    return p.returncode, _capture_read(capture), "exited"
                if time.monotonic() >= deadline:
                    _stop_group(p)
                    return 124, _capture_read(capture), "timeout"
    finally:
        try:
            os.unlink(capture)
        except OSError:
            pass


# --- every gate gets its own TMPDIR, and loses it when it exits (2026-11-19) ------------------------------------------
# Gates make scratch dirs with `mktemp -d` and remove them from a `trap ... EXIT`. A trap is not a guarantee: a gate
# stopped at its budget whose children outlive TERM gets KILL (above), and KILL runs no trap; a gate with no trap at
# all leaks on any early exit; and `rm -rf` cannot descend into a mode-000 subdir a gate left behind (an unreadable
# fixture such as worka/blind), so even a trap that ran can leave its dir. Measured on the dev machine on 2026-11-19:
# 890 `tmp.*` dirs, 8.7 GB, in $TMPDIR after ~3 days of train shard runs, which put the disk under the trains' floor
# and stalled two of them. A rule for each gate to follow cannot fix that -- the gate is the thing that did not run.
#
# So the HARNESS owns the scratch space. pargates makes one per-run root, $TMPDIR/rwpg-<pid>-XXXXXX, and runs each
# gate with TMPDIR=<root>/g.XXXXXX -- so a bare `mktemp -d`, Python's tempfile, and the binary's cacheDirLadder()
# (which honours $TMPDIR first) all land inside it -- and removes that dir the moment the gate is over: pass, fail,
# TIMEOUT or stop. Removal makes every directory in the tree u+rwx first (top-down, never through a symlink), so a
# mode-000 subdir goes too. The root is removed at exit, Ctrl-C included (the stop path leaves through sys.exit);
# a pargates that was itself SIGKILLed cannot clean up, so each run first removes any rwpg-<pid>-* root whose pid is
# no longer alive. A gate that sets its own TMPDIR (e.g. `export TMPDIR="$TMP/cache"`) is unaffected: its $TMP is
# made under the dir pargates handed it, so it goes with it. The harness's OWN files (the timings file, the failure
# logs) stay where tempfile.gettempdir() puts them for pargates, never inside a per-run root.
# macOS: /usr/bin/mktemp does NOT honour $TMPDIR for a name it makes up itself (bare `mktemp -d`, `mktemp -t p`) -- it
# asks confstr(_CS_DARWIN_USER_TEMP_DIR) first (man mktemp, macOS 26), which is the per-user T/ dir the leak filled.
# GNU mktemp on the Linux legs does honour it. So on macOS the run root also holds bin/mktemp, first on every gate's
# PATH: a call that names no template of its own gets `-p "$TMPDIR"` (the Linux behaviour); a call that names one, or
# its own -p/--tmpdir, is passed through untouched (-p would re-root an absolute template under it).
# A side effect, stated: gates no longer share one warm ripwire cache through $TMPDIR/ripwire -- each gate's cache is
# its own, which is the isolation the private-TMPDIR gates (compactlegendcheck, shapingflagcheck) already chose.
_RUN_ROOT_RE = re.compile(r"^rwpg-(\d+)-")
gate_tmp_leftover = []          # gate scratch dirs that could not be removed after the gate exited (reported, never fatal)


def _rm_tree(path):
    """Remove `path` whatever modes the gate left inside it -> True when it is gone. Two passes, because a descendant
    that escaped the gate's group can still be writing while the first one runs."""
    for _ in range(2):
        if not os.path.lexists(path):
            return True
        try:
            st = os.lstat(path)
            if stat.S_ISDIR(st.st_mode):
                os.chmod(path, st.st_mode | stat.S_IRWXU)
        except OSError:
            pass
        for dp, dns, _fns in os.walk(path):
            for dn in dns:          # top-down: open each subdir up BEFORE os.walk tries to list it
                sub = os.path.join(dp, dn)
                try:
                    st = os.lstat(sub)
                    if stat.S_ISDIR(st.st_mode):        # a symlink is never chmod'ed: that would follow it out of the tree
                        os.chmod(sub, st.st_mode | stat.S_IRWXU)
                except OSError:
                    pass
        shutil.rmtree(path, ignore_errors=True)
    return not os.path.lexists(path)


def _pid_alive(pid):
    try:
        os.kill(pid, 0)
    except ProcessLookupError:
        return False
    except OSError:
        pass                        # EPERM: alive, someone else's
    return True


def _sweep_dead_run_roots(base):
    """Remove the per-run roots of pargates runs that died without cleaning up (SIGKILL, power loss)."""
    try:
        names = os.listdir(base)
    except OSError:
        return
    for name in names:
        m = _RUN_ROOT_RE.match(name)
        if m is None or int(m.group(1)) == os.getpid() or _pid_alive(int(m.group(1))):
            continue
        path = os.path.join(base, name)
        try:
            if os.lstat(path).st_uid != os.getuid() or not os.path.isdir(path) or os.path.islink(path):
                continue
        except OSError:
            continue
        _rm_tree(path)


MKTEMP_SHIM = r'''#!/bin/sh
# test/pargates.py (macOS): give a template-less mktemp the per-gate $TMPDIR, as GNU mktemp does; see pargates.py
[ -n "${TMPDIR:-}" ] || exec @REAL@ "$@"
skip=0
for a in "$@"; do
    if [ "$skip" = 1 ]; then skip=0; continue; fi
    case "$a" in
        -p*|--tmpdir*) exec @REAL@ "$@" ;;
        --) exec @REAL@ "$@" ;;
        -*t) skip=1 ;;
        -*) ;;
        *) exec @REAL@ "$@" ;;
    esac
done
exec @REAL@ -p "$TMPDIR" "$@"
'''


def _make_run_root():
    base = tempfile.gettempdir()
    _sweep_dead_run_roots(base)
    rr = tempfile.mkdtemp(prefix=f"rwpg-{os.getpid()}-", dir=base)
    real = shutil.which("mktemp")
    if sys.platform == "darwin" and real:
        os.mkdir(os.path.join(rr, "bin"))
        shim = os.path.join(rr, "bin", "mktemp")
        with open(shim, "w") as fh:
            fh.write(MKTEMP_SHIM.replace("@REAL@", real))
        os.chmod(shim, 0o755)
    return rr


# The per-gate dir is named g.XXXXXX, never after the gate: every path the binary prints under it lands in the gate's
# stdout/stderr, and a gate that greps its output for a word in its own name (sidecarsymlinkcheck's h2 arm refuses any
# stderr holding "symlink") then reads the harness's path as the binary's words (train 1119g shard 2).
def _gate_tmpdir(g):
    return tempfile.mkdtemp(prefix="g.", dir=run_tmp_root)


def _drop_gate_tmpdir(path):
    if not _rm_tree(path):
        with running_lock:
            gate_tmp_leftover.append(path)


def _drop_run_root():
    if run_tmp_root is not None:
        _rm_tree(run_tmp_root)


run_tmp_root = None             # made just before the first gate starts; see _make_run_root()
timed_out = set()               # gates whose LATEST run ended at its budget; run() keeps it under running_lock


def run(g):
    # PYTHONDONTWRITEBYTECODE: a gate that imports a module straight out of the checkout (agentlooplockcheck:
    # bench/agentloop/; aiderbytescheck: bench/headtohead/r4-2026-08-06/) would otherwise have Python drop a
    # __pycache__/ beside it. That directory is gitignored, so the tree tripwire below cannot see it, and its
    # name is on the crawl's built-in denylist, so every crawl of the live repo still counts it
    # (corpus_pruned_dirs=). Created between the two re-crawls of pagingsweepcheck's cold grep (G) pair, it
    # made that pair disagree on main twice (CI runs 34534320580, 34536435376). pargatescheck.sh pins it.
    env = dict(os.environ, RIPWIRE_BIN=binp, PYTHONDONTWRITEBYTECODE="1")
    # The gate's own inner alarms (a perl `alarm` around one ripwire call) were calibrated on an idle dev machine too;
    # the factor this harness already applies to the gate's whole budget is handed down so a gate can scale the one
    # call that is CPU-bound by tree size (cppqualcheck's cold repo-root parse; CI-FLAKES 2026-10-27). pargatescheck pins it.
    env["PARGATES_BUDGET_SCALE"] = f"{budget_scale:g}"
    scaled_default = int( round( DEFAULT_TIMEOUT_SEC * budget_scale ) )
    if g in GATE_BUDGET_SEC:
        # A declared entry is a FLOOR, not a ceiling: it is the number below which this gate would be a
        # hang even on an idle machine. It must never buy the gate LESS time than an undeclared one gets.
        declared = GATE_BUDGET_SEC[g]
        limit = max( declared, scaled_default )
        scaled = "" if limit == declared else f", declared {declared}s raised to the scaled default {DEFAULT_TIMEOUT_SEC}s x --budget-scale {budget_scale:g}"
    else:
        limit = scaled_default
        scaled = "" if budget_scale == 1.0 else f", default {DEFAULT_TIMEOUT_SEC}s x --budget-scale {budget_scale:g}"
    t0 = time.time()
    if stop_signal is not None:
        return g, 128 + stop_signal, 0.0, "", False     # pargates is stopping: no gate starts after the signal
    with running_lock:
        running.add(g)          # the tree tripwire names whoever is in flight when it sees new dirt
        timed_out.discard(g)
    gtmp = _gate_tmpdir(g)
    env["TMPDIR"] = gtmp
    if os.path.isdir(os.path.join(run_tmp_root, "bin")):
        env["PATH"] = os.path.join(run_tmp_root, "bin") + os.pathsep + env.get("PATH", "")
    try:
        rc, raw, how = run_gate(["bash", os.path.join(testdir, g)], env, limit)
    finally:
        with running_lock:
            running.discard(g)
        _drop_gate_tmpdir(gtmp)
    if how == "timeout":
        with running_lock:
            timed_out.add(g)
    if how == "stopped":
        return g, rc, round(time.time() - t0, 1), "", False
    out = raw.decode("utf-8", "replace")
    if how == "timeout":
        # the budget itself is part of the message -- a red names its own declared budget instead of
        # making the reader go look it up in GATE_BUDGET_SEC. Whatever the gate managed to print before
        # the budget expired, and while its group was being stopped, is kept ahead of it: a gate killed at
        # 300 s that had already announced a failing arm used to report ONLY the word TIMEOUT.
        out += f"\nTIMEOUT after {limit}s (declared budget={limit}s{scaled})"
    rc, out = fail_ndebug_skips(rc, out)     # before the classification: an NDEBUG skip on a dev build is no skip
    # SKIPPED vs PASSED -- the gate's first verdict decides; see classify_skipped() for the rule and the red
    # that produced it (a byte window over a transcript whose origin moves with the checkout's pathname).
    skipped = classify_skipped(rc, out)
    report = ""
    if skipped:
        report = skip_report(out)            # bounded, and guaranteed to carry the declaration itself
    elif rc != 0:
        # best-effort: a full-output write that fails must never turn the report into a second failure.
        logpath = "(not written)"
        try:
            d = _fail_log_dir()
            os.makedirs(d, exist_ok=True)
            logpath = os.path.join(d, g + ".log")
            with open(logpath, "w") as fh:
                fh.write(out)
        except OSError:
            logpath = "(not written)"
        report = failure_report(out, logpath)
    return g, rc, round(time.time() - t0, 1), report, skipped


# --- shared-binary tripwire ---------------------------------------------------------------------
# A gate that rebuilds the binary under test hands every CONCURRENT gate either a missing file
# (rc=2, "no ripwire binary") or one the loader refuses while the linker still holds it
# (ETXTBSY -> exit 126, printed as "Permission denied"). CI run 31145553507 lost 126 of 361 gates
# that way to naminglocalscheck.sh's old source-mutation arm, and every one of the 126 reported a
# plausible-looking failure of its OWN subject -- swiftcheck "non-deterministic", rubymetricscheck
# "ccx should be > 0", type3check "XML not well-formed". Reading that log costs an hour before the
# common cause is visible. Fingerprint the binary before and after: if it moved, say so first, and
# say it loudly enough that nobody triages the 126 individually.
def _bin_fingerprint():
    try:
        st = os.stat(binp)
        return (st.st_size, st.st_mtime_ns, st.st_ino)
    except OSError:
        return None


# --- shared-tree tripwire ----------------------------------------------------------------------
# The sibling of the binary tripwire above, for the OTHER thing every gate shares: the checkout. A
# gate that writes a transient file anywhere under the repo root -- a probe copy beside the script
# it copies, an appended function it then `git checkout`s away -- makes `git status --porcelain`
# non-empty for as long as the file exists, and every stamped verb (--for, --pr-context,
# --edit-check, --slice, --situ, --hotspots, --doctor, ...) reads exactly that command, from ANY
# crawl root inside the checkout, for the `+dirty` half of its at="<sha>[+dirty]" anchor
# (src/gitstamp.h stampAt). CI run 34298150602, macOS plain shard 2/2: tokenbudgetcheck's `--for`
# determinism arm got est_tokens 3949 then 3947 -- the six bytes of "+dirty" at 2.5 B/tok -- while
# gateexitcheck, three worker slots away, had test/gateexitfix/.gateprobe.*.sh on disk. The red
# named an innocent gate on an innocent tree, and the issue thread named a third gate that had
# never written outside its own mktemp at all.
#
# So: baseline `git status` before the run, sample it while the run is in flight, and report every
# NEW line together with the gates that were running when it was seen. This is a SAMPLER (every
# PARGATES_DIRT_POLL_SEC, default 0.25 s): a window shorter than the interval can be missed, so a
# clean report is "none found", never "none exists" -- the floor rule the binary applies to its own
# counts. A hit FAILS the run: a writer is a defect whether or not a determinism arm happened to be
# reading in that window, and the same suite would only flake somewhere else next time.
# `--no-optional-locks` keeps the sampler from ever taking the index lock a gate might need.
#
# Its blind spot is a write git ignores. That is usually harmless, because the crawl skips gitignored paths
# too -- EXCEPT a directory whose NAME is on the crawl's own denylist (build, __pycache__, node_modules, ...):
# a crawl of the live repo still counts it in corpus_pruned_dirs= while `git status` stays empty. Python's
# bytecode cache was one such writer (see run()'s PYTHONDONTWRITEBYTECODE); a clean report stays "none found".
DIRT_POLL_SEC = float(os.environ.get("PARGATES_DIRT_POLL_SEC", "0.25"))


def _tree_dirt():
    """The set of `git status --porcelain` lines for the shared checkout, or None when git cannot
    answer (no git, not a repository, a lock held elsewhere) -- a skipped sample, never a false clean."""
    try:
        p = subprocess.run(["git", "--no-optional-locks", "-C", root, "status", "--porcelain", "--untracked-files=all"],
                           stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, timeout=60)
    except (OSError, subprocess.TimeoutExpired):
        return None
    if p.returncode != 0:
        return None
    return set(p.stdout.decode("utf-8", "replace").splitlines())


running = set()                 # gates in flight right now; run() keeps it under running_lock
running_lock = threading.Lock()
dirt_baseline = _tree_dirt()    # None: git cannot see this root -- the tripwire is disarmed, and says so
dirt_seen = {}                  # status line -> [first_t, last_t, samples, gates running when seen]
dirt_stop = threading.Event()


def _dirt_sample():
    now = _tree_dirt()
    if now is None:
        return
    new = now - dirt_baseline
    if not new:
        return
    with running_lock:
        snap = sorted(running)
    t = round(time.time() - t0, 1)
    for ln in new:
        e = dirt_seen.setdefault(ln, [t, t, 0, set()])
        e[1] = t
        e[2] += 1
        e[3].update(snap)


def _dirt_watch():
    while not dirt_stop.wait(DIRT_POLL_SEC):
        _dirt_sample()


bin_before = _bin_fingerprint()
bin_build_type = build_type_of(binp)        # None: --version names no build type -- the NDEBUG-skip check is disarmed, and says so
polices_ndebug_skips = bin_build_type is not None and bin_build_type not in NDEBUG_BUILD_TYPES

run_tmp_root = _make_run_root()
atexit.register(_drop_run_root)     # every exit: the summary's sys.exit, the stop path's, an uncaught exception
t0 = time.time()
dirt_thread = None
if dirt_baseline is not None:
    dirt_thread = threading.Thread(target=_dirt_watch, name="tree-dirt-tripwire", daemon=True)
    dirt_thread.start()
results = []
with cf.ThreadPoolExecutor(max_workers=jobs) as ex:
    for r in ex.map(run, parallel_gates):
        results.append(r)
        if stop_signal is None:
            sys.stderr.write("s" if r[4] else ("." if r[1] == 0 else "X"))
            sys.stderr.flush()
for g in exclusive_gates:
    r = run(g)
    results.append(r)
    if stop_signal is None:
        sys.stderr.write("s" if r[4] else ("." if r[1] == 0 else "X"))
        sys.stderr.flush()
sys.stderr.write("\n")
first_results = list(results)       # the parallel pass as it ran: what the timings file and the slowness tripwire measure
alone = {}                          # gate -> (how its first run ended, the alone retry's result)
alone_capped = 0                    # > 0: that many gates qualified, more than ALONE_RETRY_MAX, and none was retried
if alone_retry and stop_signal is None:
    cands = [i for i, r in enumerate(results)
             if r[1] != 0 and not r[4] and (r[0] in timed_out or r[0] in load_timing_gates)]
    if len(cands) > ALONE_RETRY_MAX:
        alone_capped = len(cands)
    elif cands:
        sys.stderr.write("alone retry: ")
        for i in cands:
            g = results[i][0]
            first = f"TIMEOUT at {results[i][2]}s" if g in timed_out else f"rc={results[i][1]} (named in {LOAD_TIMING_LIST})"
            r = run(g)
            if stop_signal is not None:
                break
            if r[1] != 0:
                r = (r[0], r[1], r[2], f"first run (parallel): {first}; alone retry: rc={r[1]}\n" + r[3], r[4])
            alone[g] = (first, r)
            results[i] = r
            sys.stderr.write("s" if r[4] else ("a" if r[1] == 0 else "X"))
            sys.stderr.flush()
        sys.stderr.write("\n")
alone_passed = sorted(g for g, (_first, r) in alone.items() if r[1] == 0 and not r[4])
if stop_signal is not None:
    # a stopped run proved nothing and measured nothing: no summary, no --json, no timings for the next LPT sort
    print(f"pargates: stopped by {signal.Signals(stop_signal).name} before the suite finished -- every gate still running had its "
          f"whole process group stopped (TERM, then KILL after {KILL_GRACE_SEC}s), and no gate started after the signal")
    sys.exit(128 + stop_signal)
if dirt_thread is not None:
    dirt_stop.set()
    dirt_thread.join()
    _dirt_sample()          # one last look: a file a gate LEFT BEHIND is a hit with no gate in flight

bin_after = _bin_fingerprint()
bin_moved = bin_before != bin_after

fails = [r for r in results if r[1] != 0]
skips = [r for r in results if r[4]]
slow = sorted(first_results, key=lambda r: -r[2])[:8]

# Persist fresh durations for next run's LPT sort. Best-effort: a write failure (read-only temp
# dir, a concurrent pargates run racing us) must not turn a passing gate run into a failing one --
# worst case the next run just falls back to whatever it could load, same as a missing file today.
# Written via a pid-suffixed temp file + os.replace so a concurrent writer never sees a half-written
# JSON file (os.replace is an atomic rename on POSIX).
try:
    tpath = _timings_path()
    ttmp = f"{tpath}.tmp{os.getpid()}"
    with open(ttmp, "w") as fh:
        json.dump({g: dt for g, rc, dt, _out, _sk in first_results}, fh)
    os.replace(ttmp, tpath)
except OSError:
    pass

# --- slowness tripwire -------------------------------------------------------------------------
# A gate that quietly grows from 1s to 8s over a series of unrelated commits is invisible in the
# "slowest" top-8 (it's still nowhere near the top) and doesn't fail anything -- so nobody notices
# until it's a 60s gate someone finally complains about. Flag it the day it happens: >=2x its own
# prior measurement AND over 5s absolute, so a gate going from 0.1s to 0.3s (3x, but trivial) stays
# quiet. Non-failing by design -- this is a heads-up, not a gate of its own, so it must never touch
# the exit code below.
tripwire = []
for g, rc, dt, _out, _sk in first_results:
    prev = prior_timings.get(g)
    if prev and dt >= 2 * prev and dt > 5.0:
        tripwire.append((g, prev, dt))

print(f"gates={len(results)} pass={len(results)-len(fails)-len(skips)-len(alone_passed)} alone_retry={len(alone_passed)} "
      f"skip={len(skips)} fail={len(fails)} wall={round(time.time()-t0,1)}s jobs={jobs}"
      + (f" tree_writes={len(dirt_seen)}" if dirt_baseline is not None else " tree_writes=unwatched"))
if bin_moved:
    print(f"\n*** THE BINARY UNDER TEST CHANGED WHILE THE SUITE RAN: {binp}")
    print(f"***   before={bin_before}  after={bin_after}")
    print("***   Some gate rebuilt it in place. Every gate that ran concurrently saw it missing")
    print("***   (rc=2) or busy (exit 126 / 'Permission denied'), so THOSE FAILURES ARE NOT REAL.")
    print("***   Find the gate that writes to the shared build tree and fix that first.")
if dirt_baseline is None:
    print("\ntree tripwire: DISARMED -- git cannot report status for this root, so a gate writing into the shared checkout goes unseen here")
if bin_build_type is None:
    print("\nndebug-skip check: DISARMED -- the binary's --version names no build type, so a gate that skips an alert arm as "
          "'compiled out' on a build that compiles alerts IN goes unseen here")
if dirt_seen:
    print(f"\n*** A GATE WROTE INTO THE SHARED CHECKOUT WHILE THE SUITE RAN: {root}")
    print(f"***   sampled every {DIRT_POLL_SEC:g}s -- a shorter window can be missed, so this list is a floor, not a total:")
    for ln, (t_first, t_last, n, gs) in sorted(dirt_seen.items(), key=lambda kv: kv[1][0]):
        who = ", ".join(sorted(gs)) if gs else "(no gate in flight -- left behind after the run)"
        print(f"***   {ln}  seen {n}x, T+{t_first}s..T+{t_last}s; running then: {who}")
    print("***   Every stamped verb reads `git status --porcelain` for its at=\"...+dirty\" bit from ANY crawl root")
    print("***   inside this checkout, so a determinism arm that ran in that window can red with the tree innocent.")
    print("***   Fix the writer first (work on a copy, or a gitignored name that is not a crawl-pruned directory")
    print("***   name -- never build/, __pycache__/ or node_modules/); only then triage the arms above.")
if skips:
    print("\nSKIPPED (ran, but proved nothing — not counted as passing):")
    for g, rc, dt, report, _ in skips:       # the 4th field is the stored REPORT, not the full transcript
        why = skip_reason(report)
        print(f"  {g}  {why}")
if alone:
    print(f"\nALONE-RETRY (rerun once, alone, after the parallel pass -- PASS(alone-retry) is not counted in pass=):")
    for g in sorted(alone):
        first, r = alone[g]
        verdict = "SKIP(alone-retry)" if r[4] else ("PASS(alone-retry)" if r[1] == 0 else f"FAIL(alone-retry) rc={r[1]}")
        print(f"  {verdict}  {g}  first run: {first}; alone: {r[2]}s")
if alone_capped:
    print(f"\nalone retry: NOT RUN -- {alone_capped} gates qualified, more than ALONE_RETRY_MAX={ALONE_RETRY_MAX}; that many reds "
          f"is not load, so each stays red as the parallel pass saw it")
if gate_tmp_leftover:
    print(f"\ngate scratch: {len(gate_tmp_leftover)} gate TMPDIR(s) could not be removed after the gate exited (a descendant "
          f"outside its process group still writing?); the run root's removal at exit tries again:")
    for d in gate_tmp_leftover:
        print(f"  {d}")
print(f"bin={binp}")
print("\nslowest:")
for g, rc, dt, _, _sk in slow:
    print(f"  {dt:6.1f}s  {g}")
if tripwire:
    print("\nSLOWER (>=2x prior measured time and over 5s -- not a failure, worth a look):")
    for g, prev, dt in sorted(tripwire, key=lambda t: -t[2]):
        print(f"  {g}  {prev:.1f}s -> {dt:.1f}s")
if fails:
    print("\nFAILURES:")
    for g, rc, dt, report, _sk in fails:
        print(f"\n=== {g} (rc={rc}, {dt}s) ===")
        print("\n".join("    " + ln for ln in report.splitlines()))
elif dirt_seen:
    print("\nNO GATE FAILED, BUT THE SUITE IS NOT CLEAN -- a gate wrote into the shared checkout (see the tree tripwire above)")
elif alone_passed:
    print(f"\nNO GATE RED, BUT {len(alone_passed)} PASSED ONLY ON AN ALONE RETRY (see ALONE-RETRY above): {' '.join(alone_passed)}")
else:
    print("\nALL PASS")

if jsonout:
    with open(jsonout, "w") as fh:
        json.dump({g: {"rc": rc, "sec": dt, "skipped": sk, "alone_retry": g in alone} for g, rc, dt, _, sk in results}, fh, indent=1)
sys.exit(1 if fails or dirt_seen else 0)
