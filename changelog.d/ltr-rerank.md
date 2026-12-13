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

**Measured** against the build without it, paired, repository-clustered 95% bootstrap:

| Benchmark | Metric | Before | After | Delta [CI] |
|---|---|---|---|---|
| Loc-Bench 560, 5-fold repo-held-out CV | file@1 | 51.3 | 56.6 | +5.4 [+2.5, +8.2] |
| | fn@5 | 37.3 | 40.9 | +3.6 [+1.1, +6.2] |
| | file@10 | 81.3 | 82.1 | +0.9 [−0.7, +2.5] |
| | fn@10 | 48.8 | 48.8 | +0.0 [−2.0, +1.7] |
| Fresh 253 (frozen, run once) | file@1 | 51.8 | 56.9 | +5.1 [+1.2, +9.0] |
| | fn@5 | 36.0 | 41.9 | +5.9 [+2.0, +9.9] |
| | file@10 | 81.0 | 81.4 | +0.4 [−0.8, +1.6] |
| | fn@10 | 45.1 | 48.6 | +3.6 [+0.0, +7.1] |

Trained on Python issues only; the effect on other languages is not yet measured.

Gates: `test/forltrfeaturescheck.sh` (the `RIPWIRE_LTR_FEATURES=<dir>/` feature dump) and `test/forltrrerankcheck.sh`.
