### Changed — one house ordered search replaces std::lower_bound and friends in every source file

`rw::sortutil::lowerBound`, `upperBound`, `equalRange` and `binarySearch` (`src/infra/sortutil.h`) now carry every
search over a sorted table in `src/` — the same contracts as the std algorithms, call shape for call shape, so output is
byte-identical (21 of 21 answers compared old vs new on Django, CPython, Transformers and this repository, map, `--for`,
`--quality-delta` and six other verbs). An integer key runs a branchless kernel (a conditional select, no mispredicted
branch: 0.55-0.83x the time of `std::lower_bound` per lookup on an M2, 1 KB to 128 MB tables); every other key, text
included, keeps std's own bisection, which the branchless loop did not beat over a string compare. A default-comparator
text search now compares through `svLess`, so it can no longer trip the Linux sanitizer leg on libstdc++'s size
subtraction.

What it does NOT mean: a faster run. A sampling profile of whole runs put ordered search at 0.03-0.12 % of on-CPU time
on every large repository measured, so the end-to-end effect is within noise; the value is one owned, gated search
(`test/searchkernelcheck.sh` proves both kernels exact against std on every call shape) rather than speed.
