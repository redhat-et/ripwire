### Changed — one warm snapshot serves every verb, and a warm Python `--for` no longer rebuilds import tables

- The verbs that read the full model, `--for` among them, and the verbs that need less used to keep a warm snapshot each, per root. They now share one, and a rich verb adds its extra rows to it the first time it needs them.
- A warm `--for` that served a Python method rebuilt two whole-corpus import tables to check one kind of base clause, one spelled with a module-scope renamed import. In the repository-study profiles that took 19 % (vllm) to 25 % (vllm-omni) of the main thread. The call graph now records those base edges once, and the warm snapshot stores them.
- Loading a warm snapshot, and building the model cold, no longer hold the reference rows twice. On a generated Python fixture (759K references, 46 MiB of them) the transient memory fell from 1.06x the reference array to 0.06x warm, and from 1.16x to 0.26x cold.

Answers are byte-identical. Gates: `test/snapsharecheck.sh`, `test/selfhookvetocheck.sh`, `test/reftransientcheck.sh`.
