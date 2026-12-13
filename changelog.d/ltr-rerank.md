### Added — a learned reranker reorders the top 50 rows of issue-sized `--for` tasks

On the routed `--for` path, a task of 200 bytes or more (an issue, not a symbol name) has the top 50 rows of its ranking reordered by
a small tree ensemble. The ensemble is 300 trees of depth 3, compiled into `src/ltrmodel_gen.h`: about 37 KB of constant tables, read
in fixed point, deterministic, with no allocation inside the walk. It reads 65 language-neutral features of each row:
- the score and each ranking pass's lift
- query-term evidence in the name, body and path
- graph distance to the top rows
- the file's rank and score
- size and complexity
- whether the task literally names the symbol, scope, file stem or directory

When rows move, the answer says so in its mention note (`[learned rerank: reordered N of the top 50 rows …]`).
`RIPWIRE_LTR=0` turns it off; output is then byte-identical to the build without it.

No LLM or embedder is involved at any stage. The model was trained offline with a hand-rolled LambdaMART (`bench/ltr/`, data
hashes in `DATA_LOCK.json`).

**Measured** against the build without it, paired, repository-clustered 95% bootstrap. The shipped model (v2) is trained on
Loc-Bench 560 plus a 2,070-instance tune set from the same repositories; its estimate is 5-fold repository-held-out CV averaged over
5 seeded partitions, scored on Loc-Bench only. The frozen fresh 253 set was run once, on the first model (v1, Loc-Bench 560 only), and
cannot be reused for v2.

| Benchmark | Metric | Before | After | Delta [CI] |
|---|---|---|---|---|
| Loc-Bench 560, repo-held-out CV, v2 (shipped) | file@1 | 51.3 | 58.5 | +7.3 [+4.4, +10.2] |
| | fn@5 | 37.3 | 43.0 | +5.6 [+2.6, +8.5] |
| | file@10 | 81.3 | 83.6 | +2.4 [+1.0, +4.1] |
| | fn@10 | 48.8 | 51.3 | +2.5 [+0.7, +4.3] |
| Fresh 253 (frozen, run once), v1 | file@1 | 51.8 | 56.9 | +5.1 [+1.2, +9.0] |
| | fn@5 | 36.0 | 41.9 | +5.9 [+2.0, +9.9] |
| | file@10 | 81.0 | 81.4 | +0.4 [−0.8, +1.6] |
| | fn@10 | 45.1 | 48.6 | +3.6 [+0.0, +7.1] |

Trained on Python issues only. On the C++ SFML commit-message set (120 instances, 21 long enough to be reranked) strict file@5 and
file@10 are unchanged, file@1 and file@3 gain one and two instances, and the gold file moved on 6 instances (5 up, 1 down within the
top 10). That is too few instances to call an improvement; other languages are not yet measured.

Gates: `test/forltrfeaturescheck.sh` (the `RIPWIRE_LTR_FEATURES=<dir>/` feature dump) and `test/forltrrerankcheck.sh`.
