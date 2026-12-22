### Added — `--flags` says when a Bash read follows a pass-through write: `after=`, `or=`, `or_literal=` (#1016, thanks @jflowers)

After `X="${X:-${Y:-}}"`, a later `${X:?}` used to read as a plain `required` read of X, so a contract check took it to
mean "the caller must set X" when setting Y is enough. Each Bash read row a pass-through write reaches now carries
`after=` (the line of the nearest such write in effect), `or=` (the other names its default reads; a JSON list) and
`or_literal="1"` (`true` in JSON) when that default can never be empty, so the `:?` cannot fail. The read itself stays
in the output and the pass-through rule does not change. The scan is lexical, like the rest of the lane: one write is
named, not the chain before it (the named write's own read carries the earlier one), and `or_literal` is claimed only
for a colon default whose word has literal text outside a command substitution. Gate: test/bashenvcheck.sh.
