### Changed — the near-miss clone walk uses the host's cores instead of one (thanks @k0d3r1s, #1105)

`--quality-delta`'s Type-3 near-miss pass profiled with the main thread alone inside the candidate walk
(#1105). The walk now partitions candidates into contiguous ranges gated beside each other (up to 8
workers by default, only once the candidate count clears 64) and merged in candidate order: the emitted
pairs and the parity counters are identical to the serial walk, which `test/clonebandcheck.sh` diffs
against the bucket walk. The work and partner-list counters (`lcsComputed`, `partnersPeak`) are outside that claim.
The worker count follows the rule of the other pools here (`poolworkers.h`): one under a `--max-memory` /
`RIPWIRE_MAX_MEMORY` below the default or under OS memory pressure, else no more than the memory left
under the hard limit and available from the OS pays for. `RIPWIRE_TYPE3_WORKERS=N` (1..64) pins it past
the ceiling of 8 and those memory gates, still at most one worker per 8 candidates. A value that is no pin
(empty, not a whole number, past 64) is refused with one stderr line and pins nothing: the walk is sized as
if the knob were unset, ceiling and memory gates included.
The pair cap keeps its exact meaning. A parallel walk that finds a comparable pair past the cap, or ends at
exactly the cap with another distinct pair after the last compared one, is discarded for the existing bucket
re-run, which decides the kept pairs, the parity counters and the cap disclosure as before. A complete walk
that ends exactly at the cap with no distinct pair after the last compared one is accepted. Which of the two
happens depends on the candidates, not on thread timing. This cuts the cost of a recompute on a multi-core
host; it does not make the pass incremental across edits, which stays a follow-up needing a persisted pair
record design. Gate: `test/clonebandcheck.sh` (uncapped and capped parity, LCS reuse, the partner bound, the
cap under forced and threaded schedules, scratch release, a range that throws, the worker count).
