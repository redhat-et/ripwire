### Changed — shorter session-start text

Claude Code sessions start with less ripwire text. The skill listing shows 8 skills with short descriptions (was 4,436 B
for 16). The other 8 skills (handoff, router, mcp, graph-query, layers, perf-target, security-scan, reuse-first) stay installed
and can be invoked by name, but are left out of the listing. When the CLAUDE.md block is present word for word, the workflow
hook leaves out the 8 lines that repeat it (1,748 -> 1,037 B). The done step now says to run `--quality-delta` once and fix the
rows that gate. Measured in an L4 slice on 12 multi-file and "how does X work" tasks, 2 runs each: P-llmd per solved task 0.84x
of 0.7.1 (90 % CI 0.72-0.95), with the same success (24/24). That arm also ran `--quality-delta` in fewer multi-file sessions
(4 of 12, against 11 of 12 on 0.7.1). The hook therefore sends the done step again. That change is not part of the measurement.
