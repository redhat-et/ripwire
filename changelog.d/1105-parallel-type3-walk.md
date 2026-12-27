### Changed — the near-miss clone walk uses the host's cores instead of one (thanks @k0d3r1s, #1105)

`--quality-delta`'s Type-3 near-miss pass profiled with the main thread alone inside the candidate walk
(#1105). The walk now partitions candidates into contiguous ranges gated beside each other (up to 8
workers, only once the candidate count clears 64) and merged in candidate order: each distinct pair is
still gated exactly once, and the emitted pairs and every counter are identical to the serial walk, which
`test/clonebandcheck.sh` W1/W2 diff against the bucket walk. The pair cap keeps its exact meaning — a
parallel result that reaches the cap is discarded and the existing bucket re-run decides the kept pairs,
the counters and the cap disclosure, as before. This cuts the cost of a recompute on a multi-core host;
it does not make the pass incremental across edits, which stays a follow-up needing a persisted pair
record design. Gate: `test/clonebandcheck.sh` (W1 uncapped parity, W2 capped parity, W3 LCS reuse, W4
partner bound).
