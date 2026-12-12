### Changed — files under a root-level vendored directory rank below the project's own

Files under a top-level `extlibs/`, `external/`, `extern/`, `3rdparty/`, `thirdparty/` or `deps/` directory now score ×0.35 in `--for`, `--query` and the MCP `for`/`pack_task` verbs. This uses the same factor as the demo/generated tier. The page view labels them `tier="vendored"`. `vendor/` and `third_party/` are not in the list because the crawl already skips them.

**What is exempt:**

- A vendored file whose stem the task names as a whole word keeps its full score. "Update miniaudio to the latest version" still finds `miniaudio.h`.
- A path or identifier the task names is still lifted by the mention anchor.

`RIPWIRE_NO_VENDOR_TIER=1` turns the tier off; the output is then byte-identical to the previous build.

**Measured** against the build before this change:

| Benchmark | Metric | Before | After | Won / lost |
|---|---|---|---|---|
| SFML (120 mined fix commits) | file@10 | 41 | 43 | +2 / −0 |
| | file@1 | 16 | 17 | +1 / −0 |
| Loc-Bench (560 issues) | every metric | | unchanged | 0 / 0 |

Gate: `test/rootvendortiercheck.sh`.
