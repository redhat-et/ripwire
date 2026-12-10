### Changed — Multi-root runs are served from a warm snapshot

`ripwire A B …` (a plugin repository beside its host, for example
vllm-omni and vllm) stored no snapshot: every warm call merged both parse caches and resolved the call graph again.
It now keeps one snapshot of the merged index, keyed on every root and on the order the roots were typed, and a call
whose roots have not changed is served from it. An edit in either root rebuilds as before. On vllm-omni with vllm beside it, a repeated `--callers` call went from 10.6-12.2 s to 1.4-1.5 s and its
peak memory from 1.4 GiB to 540 MiB; the snapshot takes 156 MB on disk (331 MB once a `--for` call adds its extra rows),
beside the 1.06 GB the two parse caches already use.
The snapshot counts against the 2 GiB cache budget and is evicted with the first root's cache, least recently used first.
