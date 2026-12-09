### Changed — the prompt router, the tool-call router and the meter default to `treatment` again

With no `~/.ripwire/meter.conf` and no `RIPWIRE_METER_ARM`, every session is now on the `treatment` arm: the Claude
Code prompt router and tool-call router inject their route, and the SessionStart primer is sent. Since issue #381 the
unconfigured default was `arm=auto`, which put about half of all sessions in the control arm with no injected advice.
`arm=auto` in `~/.ripwire/meter.conf` (or `RIPWIRE_METER_ARM=auto`) keeps the per-session A/B split, and
`arm=control` is still honoured. The router A/B registration in `docs/EVALS.md` §4 records that its window 2 closes
at this release.
