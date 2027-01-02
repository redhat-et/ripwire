### Changed — `test/binoverridecheck.sh` stops each gate at a binary that cannot run (#1212, thanks @jflowers)

binoverridecheck re-runs every gate against a stub binary that exits 77, to prove each gate honours `RIPWIRE_BIN`.
Most gates went on working for seconds or minutes after the stub had failed: the rest of their arms, repository-wide
scans, harness compiles, and in five gates a whole HEAD-binary build. The new `test/lib/binlive.sh` probe
(`binlive_or_exit`) runs `$BIN --version` once, right after a gate resolves its binary, and stops the gate with one FAIL
line when that fails. A binary that runs passes the probe and every arm runs as before. 656 gates call it.
binoverridecheck (2c) checks statically that every call names a variable it can read (and that the count matches),
that each probed gate also runs that binary in its own arms, and that no gate reassigns it after the probe.
`BINOVERRIDE_FULL=1` turns the probe off for every gate (`BINLIVE_OFF=1`), so each gate must fail in its own arms: the
slower end-to-end proof the default run gave before. `BINOVERRIDE_WEIGHTS_OUT=<path>` writes a run's per-gate seconds,
so `.github/binoverride-weights.json` can be refreshed from a measured run. A gate that used to exit 0 early on a host
without git or python3 now fails at the probe under the stub instead. @jflowers found the cost in #1212, which raises
the gate's budget.
