#!/usr/bin/env bash
# resolveworkercheck.sh — the resolve loop runs on N workers, and the ANSWER does not know it.
#
# WHAT EACH ARM IS FOR. The brief this landed under asks which arms are DETECTORS (red on the serial parent,
# so they prove the new path exists and is exercised) and which are SAFETY properties (green on both, so they
# only hold the contract). Both are stated per arm below, and the arm names say it too.
#
#   (A) DETECTOR  — the RIPWIRE_RESOLVE_THREADS knob exists at all: a value that is not a whole number in range
#                   is refused with one stderr line. The serial parent has no such knob and prints nothing.
#   (B) DETECTOR  — the pool really splits: `[mem] resolve_workers n=` is printed, and n > 1 on a corpus with
#                   enough references to split. The parent prints no such line, and could not report n > 1.
#   (C) DETECTOR  — the knob is obeyed: n == 1 at RIPWIRE_RESOLVE_THREADS=1, and n == 4 at =4.
#   (D) SAFETY    — stdout is byte-identical at 1, 2, 3, 8 and 17 workers, and a 17-worker run repeated is
#                   identical to itself. Green on the parent too (it has one code path), which is the point:
#                   this arm is the CHECK on the ordering claim, never the claim. What makes the order fixed is
#                   stated in src/resolveworker.h above resolveRanges — whole-file ascending ranges assigned
#                   statically, buffers concatenated in worker-index order, integer counters summed, and an edge
#                   accumulator whose keys no two workers share, so no float is ever added across a boundary.
#   (E) SAFETY+   — the RIPWIRE_STATS ask counters are EQUAL across worker counts (one ask per reference, so a
#                   split cannot change them), while the work counters (memo builds and walks) never fall. On
#                   the parent the two runs are the same code and the arm is trivially green; here it is the
#                   real statement that a split memo multiplies MISSES and nothing else.
#   (F) SAFETY    — a multi-worker answer is still well-formed XML.
#   (K) DETECTOR  — a whole-table memo that is a pure function of tables every worker shares is BUILT ONCE,
#                   whatever the worker count: `[mem] memo_builds` reads 1 per memo at 1, 2 and 8 workers. Red on
#                   the per-worker-memo parent, where each count is the worker count (lane RESOLVE-SHARED-MEMOS,
#                   r1204 finding M-1). A count, never a clock or a footprint reading.
#   (L) DETECTOR  — a MiB knob past UINT64_MAX / 1 MiB never wraps to a tiny byte budget: the resolve knob at
#                   2^44 MiB (2^64 bytes, which wraps to 0) is refused with its one stderr line and leaves the pool
#                   exactly as the control 2^44 - 1 MiB does; the test seam RIPWIRE_TEST_MEM_AVAILABLE_MB at
#                   2^44 + 1 MiB (wraps to 1 MiB) falls back to the OS reading. Neither is cap=memory n=1.
#                   Red on 3b0103d5f (CodeRabbit #1018 O23).
#
# Usage: resolveworkercheck.sh [ROOT] [RIPWIRE_BIN]
set -u

root=${1:-.}
bin=${RIPWIRE_BIN:-${2:-./build/ripwire}}   # RIPWIRE_BIN first, as every gate: binoverridecheck (4) caught this one running ./build/ripwire under a failing stub
if [ ! -x "$bin" ]; then
  echo "resolveworkercheck: no binary at $bin" >&2
  exit 2
fi

tmp=$(mktemp -d) || exit 2
trap 'rm -rf "$tmp"' EXIT
fail=0
note() { printf '%s\n' "$1"; }
bad() { printf 'FAIL %s\n' "$1"; fail=1; }

# the corpus: the repo itself, which is large enough that the pool splits it (kMinRefsPerResolveWorker = 20000)
corpus=$root
refs=$(RIPWIRE_STATS=1 "$bin" "$corpus" --no-cache 2>&1 >/dev/null | sed -n 's/.*family references size=\([0-9]*\).*/\1/p' | head -1)
if [ -z "$refs" ]; then
  bad "(pre) RIPWIRE_STATS printed no reference count for $corpus"
  exit $fail
fi
note "resolveworkercheck: $corpus has $refs references"
if [ "$refs" -lt 40000 ]; then
  bad "(pre) $corpus has $refs references — under 40000 the pool cannot split and arms (B)-(E) would pass vacuously"
  exit $fail
fi

workers_of() {   # $1 = RIPWIRE_RESOLVE_THREADS ("" = default)
  if [ -z "$1" ]; then
    RIPWIRE_STATS=1 "$bin" "$corpus" --no-cache 2>&1 >/dev/null | sed -n 's/.*resolve_workers n=\([0-9]*\).*/\1/p' | head -1
  else
    RIPWIRE_RESOLVE_THREADS="$1" RIPWIRE_STATS=1 "$bin" "$corpus" --no-cache 2>&1 >/dev/null | sed -n 's/.*resolve_workers n=\([0-9]*\).*/\1/p' | head -1
  fi
}

# ── (A) DETECTOR: the knob is refused by name on a bad value ───────────────────────────────────────────────
refusal=$( RIPWIRE_RESOLVE_THREADS=not-a-number "$bin" "$corpus" --no-cache 2>&1 >/dev/null | grep -c 'ignoring RIPWIRE_RESOLVE_THREADS' )
if [ "$refusal" -lt 1 ]; then
  bad "(A) RIPWIRE_RESOLVE_THREADS=not-a-number was not refused by name — the knob is missing (the serial parent fails here)"
else
  note "ok (A) a bad RIPWIRE_RESOLVE_THREADS is refused by name"
fi

# ── (B) DETECTOR: the pool reports its split, and it IS a split ────────────────────────────────────────────
wdefault=$(workers_of "")
if [ -z "$wdefault" ]; then
  bad "(B) no '[mem] resolve_workers n=' line — the resolve pool is not there (the serial parent fails here)"
elif [ "$wdefault" -lt 2 ]; then
  bad "(B) the default run used $wdefault worker on $refs references — the parallel path is not exercised"
else
  note "ok (B) the default run split $refs references over $wdefault workers"
fi

# ── (C) DETECTOR: the knob is obeyed ───────────────────────────────────────────────────────────────────────
w1=$(workers_of 1)
w4=$(workers_of 4)
if [ "$w1" != "1" ]; then
  bad "(C) RIPWIRE_RESOLVE_THREADS=1 reported n=$w1, expected 1"
elif [ "$w4" != "4" ]; then
  bad "(C) RIPWIRE_RESOLVE_THREADS=4 reported n=$w4, expected 4"
else
  note "ok (C) the worker count follows the knob (1 and 4)"
fi

# ── (D) SAFETY: the answer is the same bytes at every worker count, and a repeat is the same bytes ─────────
for n in 1 2 3 8 17; do
  RIPWIRE_RESOLVE_THREADS=$n "$bin" "$corpus" --no-cache > "$tmp/w$n" 2>/dev/null
done
RIPWIRE_RESOLVE_THREADS=17 "$bin" "$corpus" --no-cache > "$tmp/w17b" 2>/dev/null
same=1
for n in 2 3 8 17; do
  if ! cmp -s "$tmp/w1" "$tmp/w$n"; then
    bad "(D) $n workers wrote different bytes than 1 worker"
    same=0
  fi
done
if ! cmp -s "$tmp/w17" "$tmp/w17b"; then
  bad "(D) two 17-worker runs wrote different bytes — the merge depends on the schedule"
  same=0
fi
if [ "$same" = 1 ]; then
  note "ok (D) 1 / 2 / 3 / 8 / 17 workers write one answer, and 17 twice writes it twice"
fi

# ── (E) SAFETY+: asks are equal across worker counts; memo work never falls ────────────────────────────────
stats_of() { RIPWIRE_RESOLVE_THREADS="$1" RIPWIRE_STATS=1 "$bin" "$corpus" --no-cache 2>&1 >/dev/null | grep '^\[mem\]' > "$2"; }
stats_of 1 "$tmp/s1"
stats_of 17 "$tmp/s17"
num() { sed -n "s/.*\[mem\] $2 .*$3=\([0-9]*\).*/\1/p" "$1" | head -1; }
asks_ok=1
# ONE ask per reference (or per candidate of one), so a split cannot change the total. Measured on envoy,
# 1 worker vs 17: every one of these was equal to the byte. The counters NOT in this list — plausible
# owned_asks, canon_split asks, subclass_walk clause_asks, meant_asks, base_edges pairs — are out-of-LINE
# asks, which a memo hit would have skipped, so they belong with the work counters below.
for pair in "recv_cone asks" "recv_method asks" "guarded_walk calls" "guarded_answer asks" "inherited asks" \
            "reach_by_name asks" "alias_walk calls" "arrow_walk calls"; do
  set -- $pair
  a=$(num "$tmp/s1" "$1" "$2"); b=$(num "$tmp/s17" "$1" "$2")
  if [ -z "$a" ] || [ -z "$b" ]; then
    bad "(E) [mem] $1 $2 is missing from one of the two runs"
    asks_ok=0
  elif [ "$a" != "$b" ]; then
    bad "(E) [mem] $1 $2 is $a on 1 worker and $b on 17 — one ask per reference must not depend on the split"
    asks_ok=0
  fi
done
for pair in "recv_cone builds" "recv_method walks" "guarded_walk walks" "plausible reads" "inherited walks" \
            "plausible owned_asks" "canon_split asks" "subclass_walk clause_asks" "subclass_walk clause_reads" "base_edges pairs"; do
  set -- $pair
  a=$(num "$tmp/s1" "$1" "$2"); b=$(num "$tmp/s17" "$1" "$2")
  if [ -z "$a" ] || [ -z "$b" ]; then
    bad "(E) [mem] $1 $2 is missing from one of the two runs"
    asks_ok=0
  elif [ "$b" -lt "$a" ]; then
    bad "(E) [mem] $1 $2 FELL from $a to $b across the split — a per-worker memo cannot serve more"
    asks_ok=0
  fi
done
if [ "$asks_ok" = 1 ]; then
  note "ok (E) every ask total is split-invariant; no memo did less work on 17 workers than on 1"
fi

# ── (F) SAFETY: a multi-worker answer is well-formed ───────────────────────────────────────────────────────
if command -v xmllint > /dev/null 2>&1; then
  if xmllint --noout "$tmp/w17" 2>/dev/null; then
    note "ok (F) the 17-worker answer is well-formed XML"
  else
    bad "(F) the 17-worker answer is not well-formed XML"
  fi
else
  note "skip (F) xmllint is not installed"
fi

# ── (G) DETECTOR: the diminishing-returns ceiling binds ────────────────────────────────────────────────────
# Measured on llvm (PLAN_PROFILE_AUDIT_2026-11-30 15.1b): 8 -> 18 workers buys 3.4% wall for 36% peak RSS, and
# 15.1e: at 18 the cold index passes the memory figure the README publishes, while at 8 it does not. So the
# default is capped at kResolveWorkerDiminishing however many cores the machine has. Before the cap this run
# reported one worker per core (18 here), so this arm is RED on the pre-cap build.
cores=$( { sysctl -n hw.ncpu 2>/dev/null || nproc 2>/dev/null; } | head -1 )
ceiling=8
if [ -z "$cores" ] || [ "$cores" -le "$ceiling" ] 2>/dev/null; then
  note "skip (G) this machine reports ${cores:-?} core(s); the ceiling of $ceiling cannot bind below it"
else
  wdef=$( workers_of "" )
  if [ -z "$wdef" ]; then
    bad "(G) no resolve_workers line on a default run"
  elif [ "$wdef" -gt "$ceiling" ] 2>/dev/null; then
    bad "(G) the default used $wdef workers on a $cores-core machine — the ceiling of $ceiling did not bind (pre-cap build?)"
  elif [ "$wdef" -ge "$cores" ] 2>/dev/null; then
    bad "(G) the default used $wdef workers, one per core — the ceiling did not bind"
  else
    note "ok (G) the default capped at $wdef workers on a $cores-core machine (ceiling $ceiling)"
  fi
fi

# ── (H) DETECTOR: the MEMORY cap binds, and is what chose the number ───────────────────────────────────────
# RIPWIRE_RESOLVE_MEMORY_MB is the budget the pool may add on top of the footprint ingest already spent; it
# exists so this arm can exercise the cap on a machine with memory to spare, exactly as RIPWIRE_RESOLVE_THREADS
# exists for arm (D). A budget of 1 MiB cannot fit even one worker's state, so the floor of ONE worker must hold.
wmem=$( RIPWIRE_RESOLVE_MEMORY_MB=1 RIPWIRE_STATS=1 "$bin" "$corpus" --no-cache 2>&1 >/dev/null \
        | sed -n 's/.*resolve_workers n=\([0-9]*\).*/\1/p' | head -1 )
if [ -z "$wmem" ]; then
  bad "(H) no resolve_workers line under RIPWIRE_RESOLVE_MEMORY_MB=1"
elif [ "$wmem" != "1" ]; then
  bad "(H) RIPWIRE_RESOLVE_MEMORY_MB=1 left $wmem workers — a 1 MiB budget fits no worker, so the memory cap did not bind"
else
  note "ok (H) a 1 MiB pool budget cuts the pool to one worker (the memory cap binds, and never below one)"
fi

# ── (I) SAFETY: a memory-capped run is the same ANSWER ─────────────────────────────────────────────────────
# The cap changes how many workers run, and arm (D) already proves the worker count cannot change the answer.
# This arm proves the CAP reaches that same guarantee rather than some other path.
RIPWIRE_RESOLVE_MEMORY_MB=1 "$bin" "$corpus" --no-cache > "$tmp/capped" 2>/dev/null
if cmp -s "$tmp/w1" "$tmp/capped"; then
  note "ok (I) a memory-capped answer is byte-identical to the one-worker answer"
else
  bad "(I) the memory-capped answer differs from the one-worker answer — the cap changed the ANSWER, not just the pool"
fi

# ── (J) DISCLOSURE: the stats line says WHICH term chose the worker count ──────────────────────────────────
# Honesty in output (CONTRIBUTING non-negotiable 3): a reader who sees n=8 on an 18-core machine must be able to
# tell a ceiling from a memory cut from a small corpus, without reading the source.
capline=$( RIPWIRE_STATS=1 "$bin" "$corpus" --no-cache 2>&1 >/dev/null | sed -n 's/.*\(resolve_workers .*\)/\1/p' | head -1 )
case "$capline" in
  *cap=cores*|*cap=work*|*cap=memory*|*cap=ceiling*)
    note "ok (J) the stats line names the term that chose the count: $capline" ;;
  *)
    bad "(J) resolve_workers does not disclose which term bound (want cap=cores|work|memory|ceiling): $capline" ;;
esac

# ── (K) DETECTOR: the shared whole-table memos are built ONCE at any worker count ──────────────────────────
# canonByName's split index (and the Java member map's), the base-edge CSR, the Java member map and the
# owner-is-a-class bytes are pure functions of tables that are final before the pool starts. Built per worker
# they cost their bytes and their build once per worker; `[mem] memo_builds` counts the builds. The corpus must
# ASK for the lazy ones (the 1-worker count is 1, not 0), or the arm would pass on a memo nobody built.
# Two corpora: the repo, and its test/ tree — on the per-worker parent the repo has ONE worker asking CANON-SPLIT (the
# count is 1 there before the fix), while test/ has several (canon_split=2 at 8 workers), so the arm is red on every
# memo it names. The run's exit status is checked before its stats are read: a crashed run prints no verdict.
memo_ok=1
for kc in "$corpus" "$root/test"; do
  for n in 1 2 8; do
    RIPWIRE_RESOLVE_THREADS=$n RIPWIRE_STATS=1 "$bin" "$kc" --no-cache > /dev/null 2> "$tmp/k.err"
    krc=$?
    if [ "$krc" != 0 ]; then
      bad "(K) the run on $kc at $n worker(s) exited $krc"
      memo_ok=0
      continue
    fi
    line=$( grep -F '[mem] memo_builds ' "$tmp/k.err" | head -1 )
    if [ -z "$line" ]; then
      bad "(K) no '[mem] memo_builds' line on $kc at $n worker(s) — the counter is missing"
      memo_ok=0
      continue
    fi
    for memo in canon_split base_edges java_members owner_class_bit; do
      got=$( printf '%s\n' "$line" | sed -n "s/.* $memo=\([0-9]*\).*/\1/p" )
      if [ "$got" != "1" ]; then
        bad "(K) memo_builds $memo=${got:-?} on $kc at $n worker(s), want 1 — the memo is built per worker (or never asked for): $line"
        memo_ok=0
      fi
    done
    got=$( printf '%s\n' "$line" | sed -n 's/.* java_canon_split=\([0-9]*\).*/\1/p' )
    if [ -z "$got" ] || [ "$got" -gt 1 ]; then
      bad "(K) memo_builds java_canon_split=${got:-?} on $kc at $n worker(s), want 0 or 1: $line"
      memo_ok=0
    fi
  done
done
if [ "$memo_ok" = 1 ]; then
  note "ok (K) every shared memo is built once at 1, 2 and 8 workers, on the repo and on test/"
fi

# ── (L) DETECTOR: a MiB knob that would wrap a 64-bit byte count is not a zero-byte budget ─────────────────
# 2^44 MiB is 2^64 bytes, which wraps to 0: before the fix the resolve knob read that as a budget of nothing
# (cap=memory n=1). The seam's 0 means "unknown", so it is driven at 2^44 + 1 MiB, which wraps to 1 MiB. The control,
# 2^44 - 1 MiB, does not wrap; it must leave the pool uncut, or the arm could not tell a wrap from a cap. The refused
# resolve knob is uncapped, exactly like the control; the seam falls back to the machine's own reading, which may
# legitimately differ from the control, so there the arm asks only that the pool is not cut to one by memory.
wrapline() {   # $1 = the variable, $2 = its value -> "n=<N> cap=<term>" from the resolve_workers stats line; "RC=<n>" when the
               # run failed (CR #1030: the line is printed before the workers run, so a later failure still printed it)
  local rc
  if [ -n "$1" ]; then env "$1=$2" RIPWIRE_STATS=1 "$bin" "$corpus" --no-cache 2>"$tmp/l.err" >/dev/null; rc=$?
  else RIPWIRE_STATS=1 "$bin" "$corpus" --no-cache 2>"$tmp/l.err" >/dev/null; rc=$?; fi
  [ "$rc" -eq 0 ] || { printf 'RC=%s' "$rc"; return; }
  sed -n 's/.*resolve_workers n=\([0-9]*\).*\(cap=[a-z]*\).*/n=\1 \2/p' "$tmp/l.err" | head -1
}
# the machine's own reading (no knob): a refused seam falls back to it, and when it alone cuts the pool to one by memory, a
# wrap to 1 MiB is indistinguishable from the correct answer (CR #1030), so the seam arm is not judged then
own=$( wrapline "" "" )
judged=0
for spec in RIPWIRE_RESOLVE_MEMORY_MB:17592186044416 RIPWIRE_TEST_MEM_AVAILABLE_MB:17592186044417; do
  knob=${spec%%:*}; big=${spec#*:}
  ctl=$( wrapline "$knob" 17592186044415 )
  wrap=$( wrapline "$knob" "$big" )
  wraperr=$( cat "$tmp/l.err" )
  if [ "$knob" = RIPWIRE_TEST_MEM_AVAILABLE_MB ] && [ "$own" = "n=1 cap=memory" ]; then
    note "skip (L) $knob: this machine's own reading already cuts the pool to one by memory ('$own'), so the seam's fallback cannot show a wrap here"
    continue
  fi
  case "$ctl" in
    RC=*|n=1\ *|*cap=memory*|"")
      bad "(L) premise: the control $knob=17592186044415 gave '${ctl:-<no line>}' — the pool must be uncut there, or a wrap is invisible"
      continue ;;
  esac
  judged=$(( judged + 1 ))
  if [ -z "$wrap" ] || [ "${wrap#RC=}" != "$wrap" ] || [ "$wrap" = "n=1 cap=memory" ] || { [ "$knob" = RIPWIRE_RESOLVE_MEMORY_MB ] && [ "$wrap" != "$ctl" ]; }; then
    bad "(L) $knob=$big gave '${wrap:-<no line>}', the control '$ctl' — the MiB count wrapped to a tiny budget"
  elif [ "$knob" = RIPWIRE_RESOLVE_MEMORY_MB ] && ! printf '%s\n' "$wraperr" | grep -q "ignoring $knob=\"$big\""; then
    bad "(L) $knob=$big was not refused with the knob's one stderr line"
  else
    note "ok (L) $knob=$big does not wrap: '$wrap' (control '$ctl')"
  fi
done
[ "$judged" -ge 1 ] || bad "(L) judged $judged knobs — no vacuous pass"

if [ "$fail" = 0 ]; then
  echo "resolveworkercheck: PASS"
fi
exit $fail
