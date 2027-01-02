# binlive.sh — stop a gate at once when the binary under test does not run. SOURCED, not run.
#
# WHY (lane BINOVERRIDE-COST, 2027-01-01). test/binoverridecheck.sh proves that every gate honours RIPWIRE_BIN: it
# points RIPWIRE_BIN at a sentinel that exits 77 on every call and asserts that the gate goes red. Most gates go red in
# under a second. A few went red only after a minute or more of work that could not change the verdict: a HEAD-binary
# build (crossdirincludecheck, 222.8 s of .github/binoverride-weights.json), repository-wide static loops
# (vendorpatchcheck), git merge fixtures (mergemaincheck). That work made binoverridecheck a ~2,000 s meta-gate
# (PR #1212 had to raise its budget). A binary whose `--version` fails cannot pass any arm that runs it, so such a
# gate is already red. This helper says so in one FAIL line and exits there, before the expensive arms.
#
# What it does NOT change:
#   - A binary that runs is never stopped. `--version` exiting 0 is the only way past the probe, and every real
#     ripwire (Release, plain, asan, a wrapper script) answers it in milliseconds. No arm is skipped on it.
#   - What binoverridecheck proves. The probe runs the SAME $BIN the gate resolved from RIPWIRE_BIN. A gate that
#     ignored RIPWIRE_BIN would probe its default ./build/ripwire, pass the probe, and stay exactly as green (the
#     false-green binoverridecheck exists to catch) as it was before the probe.
#   - The exit status contract: a failed probe prints a FAIL line and exits 1, the way a gate's own `exit 1` does.
#     The binary's own stderr is left visible, so a dyld error or the sentinel's message names the cause.
#
# Usage, right after the gate's own `[ -x "$BIN" ]` presence check (the presence check keeps its exit 2):
#     . "$ROOT/test/lib/binlive.sh"
#     binlive_or_exit "$BIN" mygatecheck
# Both halves are already gated: every caller passing on the real binary proves a live binary gets through, and
# binoverridecheck's sentinel run proves a dead one stops the caller red. A probe broken to always return 0 costs only
# time (the arms then fail on the sentinel as before); one broken to always exit reds every caller on a real binary.
#
# BINLIVE_OFF=1 turns the probe into a no-op (it returns 0 without running BIN), so every gate runs its arms exactly
# as it did before the probe existed. binoverridecheck's BINOVERRIDE_FULL=1 mode sets it, to keep the old end-to-end
# proof that some arm of each gate really consumed RIPWIRE_BIN (see the (2c) comment there). Nothing else sets it.

# binlive_or_exit BIN GATE  →  returns 0 when `BIN --version` exits 0 (or BINLIVE_OFF=1); else one FAIL line, exit 1.
binlive_or_exit()
{
    [ "${BINLIVE_OFF:-}" = 1 ] && return 0
    local _rc=0
    "$1" --version >/dev/null </dev/null || _rc=$?
    [ "$_rc" -eq 0 ] && return 0
    printf '  FAIL  %s: %s --version exited %s: the binary under test does not run, so no arm that invokes it can pass; stopping before the arms\n' "$2" "$1" "$_rc"
    exit 1
}
