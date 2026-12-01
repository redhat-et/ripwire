### Changed — the call-graph build resolves references on up to eight worker threads, and the worker count is capped by the memory it would cost

Building the call graph used to resolve every reference on one thread, and that loop was 51-55% of a cold
index's wall clock on a large repository while the parse pool beside it reached 7.0x. It now runs N workers
over contiguous whole-file ranges of the reference list.

**Measured at the new default, on llvm-project** (180,650 tracked files; Release + LTO + PGO; the serial arm
is the same binary with `RIPWIRE_RESOLVE_THREADS=1`, which is the one-worker path and creates no thread):
cold index **29.55 s to 18.55 s (-37.2%)**, peak resident **3.711 GiB to 4.653 GiB (+25.4%)**. Method: three
rotations, the whole worker ladder run twice inside each rotation so drift is shared and every count carries
its own floor, medians of six runs, every run `--no-cache`. The floors were 5.3% at one worker and 3.0% at
eight, so both figures clear their own noise by an order of magnitude. Peak resident is the trustworthier
half: it held to 0.3% across runs where wall moved several percent.

**The answer does not change, and that is checked rather than claimed.** All 30 runs of that sweep were
byte-identical across 1, 2, 4, 8 and 18 workers, and `test/resolveworkercheck.sh` pins 1 / 2 / 3 / 17 workers
plus a 17-worker run against itself. The order is fixed by construction, not by a sort: ranges are cut on file
boundaries, assigned statically, and concatenated in worker-index order, so no result depends on which worker
finished first. The edge accumulator's keys are disjoint per worker, so no float is ever summed across a
worker boundary. The `RIPWIRE_STATS=1` ask counters are equal at one worker and at seventeen, while the memo
work counters never fall.

**Four terms choose the worker count, and the smallest wins.** One per core, or `RIPWIRE_RESOLVE_THREADS=<n>`;
the work there is to split (under 20,000 references per worker the one-worker path runs inline, no thread
created); the memory the workers would add; and a ceiling of **eight**, whatever the core count. The ceiling is
there because the last step of the ladder is the bad one: 8 to 18 workers buys 3.4% more wall for 36% more
peak resident. The memory term reads the hard limit the memory guard already defines - 65% of
min(RAM, cgroup `memory.max`), or `--max-memory` / `RIPWIRE_MAX_MEMORY` - subtracts what indexing has already
spent, and divides by a per-worker cost of 108 bytes per indexed symbol, calibrated on two corpora
(envoy 171,803 symbols at 100.6 B/symbol, llvm-project 1,399,403 at 107.5 B/symbol, within 7% of each other).
So a small container gets fewer workers than a workstation, and `RIPWIRE_STATS=1` prints which of the four
terms chose the number as `cap=cores|work|memory|ceiling`.

**What this does NOT mean.** Warm runs are unchanged: the graph build does not run warm, so nothing an agent
pays per query moves. The seven verbs that skip the graph build entirely are unaffected. And these are figures
from one machine and one corpus at the new default - the published comparison tables are measured separately,
under their own protocol, and are not re-stated here.
