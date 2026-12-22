### Fixed — `--quality-delta`'s borrowed-verdict facet stops flagging two chains that borrow no verdict

The defect-shape facet borrowed-verdict reported `cmd && ! ok "…" || no "…"` and `… || ! no "…"` (a negated
reporter inverts the status the next link reads, so neither chain borrows a verdict), and a `|| {` whose FAIL
reporter sits on the next line (the wrapped spelling the facet deliberately leaves alone). Neither is a row now;
the one-line brace form still is. The facet's legend and `--help` entry now say a failed PASS write runs the FAIL
reporter (not that it "prints FAIL"), name the fix as splitting the two reports, and the ack-replay sentence names
both retired facet widths (two and three bits). Gate: `test/borrowedverdictcheck.sh` (n_negpass, n_negfail,
n_brace2).
