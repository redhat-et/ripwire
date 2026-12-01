### Changed — every regex-shaped literal `--grep` that finds nothing is answered by its regex reading, with a switch

Agent sessions showed one costly miss on "where is X defined" questions. The agent wrote a regex into `--grep` (`class X|X =|function X`, `^(class a|class b)`, `struct x \{`). `--grep` searches for literal text, so it found 0 lines. The answer named the regex verb in `next=`, but the agent did not run it and paid a whole extra request with its own search tools instead.

The `--grep a|b` fix in this release answers a zero-hit literal holding a bare `|` with its regex reading, marked `literal_hits="0"`. That same path now covers every piece `pattern_meta=` names: a `|` between words, a backslash escape, `.*` or `.+` inside the pattern, a leading `^` or trailing `$`, and a bracket class. In the three replayed sessions the definition is the first hit.

- **Bounded.** The regex is the one `next=` already named (GNU grep's `a\|b` becomes `a|b`). It runs only when the regex verb accepts it. An invalid pattern, a non-portable escape or the catastrophic-backtracking family is refused there, and the literal answer is served unchanged. The scan is the regex verb's own, with the same prefilter and per-line bound. If the engine gives up on a match, the literal answer is served unchanged.
- **Unchanged elsewhere.** A literal hit anywhere (indexed, held back or unindexed), a pattern with no regex syntax, `--and`/`--not`, and `--regex` itself all answer exactly as before.
- **Switch.** `RIPWIRE_GREP_FALLBACK=0` turns the regex reading off, for `|` too. `--grep-fallback=on|off` decides over the variable in both directions. Any other value, or the flag without a literal `--grep`, is refused.
- **Not done: a bare name.** A bare identifier with 0 literal hits is not sent to `--defs`. A definition's name appears literally in its file, so 0 literal hits means no definition of that exact name is indexed, and the existing `<suggest near=>` already names the closest one.

Gate: `test/grepzerofallbackcheck.sh`.
