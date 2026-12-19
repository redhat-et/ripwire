### Added — `RIPWIRE_STAGE2`: a second stage that re-picks the head of a `--for` answer by the task's words in function bodies

A routed `--for` task of 200 characters or more takes one more pass after the learned rerank (on by default with a
learned table since the entry below; `RIPWIRE_STAGE2=0` is byte-identical to before). The leading 20 rows and every function of the
leading 5 files are scored (by the hand blend, `RIPWIRE_STAGE2_MODEL=hand`) by their place plus a BM25 match of the task's terms against each function's whole body
(term statistics local to the leading 10 files); the best 20 take the head, the head rows they displaced follow, and
every other row keeps its order. `RIPWIRE_STAGE2="<weight x10>,<headRows>,<topFiles>"` sets the three values; a
malformed value is reported on stderr and leaves the stage off. The header note names how many rows changed place.
Gate: `test/forstage2check.sh`.
