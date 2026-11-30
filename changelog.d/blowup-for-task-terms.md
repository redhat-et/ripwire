### Fixed — `--for` and `--pack-task` no longer cost quadratic time in the task string's word count

An agent's task string is pasted text, not a typed query: it can be a whole file, a log or an issue body. `kMaxUniqueQueryTerms` has capped the BM25 side of that since the 5.2 GB allocation it was written for, but **two later consumers read the task's token list uncapped**, so the walk went quadratic in the distinct word count even though the allocation stayed flat. Measured on a one-file corpus — so the cost was in the question, not the codebase:

| distinct words | before | after |
|---|---|---|
| 1,024 | 67 ms | 26 ms |
| 4,096 | 413 ms | 50 ms |
| 8,192 | 2,025 ms | 109 ms |
| 16,384 | **8,507 ms** | **296 ms** |
| 20,000 | — | 420 ms |

Per-doubling factor **4.1× → 2.2×**. Peak memory was flat throughout (12 → 22 MB before, 11 → 14 MB after), which is why this hid for so long: the guard that existed was watching the allocation, and the allocation was never the problem.

- **The name-route index now probes its keys by hash** instead of scanning them. `buildLowerNameIndex` deduplicated the query's words with a linear `find` over a growing vector (quadratic in the word count on its own), then `noteWholeNameDef` scanned every key per symbol and `countNameCarriers` scanned every key per name *subtoken* and re-zeroed a per-key vector per symbol. All four are hash probes now, with a touched-list so clearing costs what was marked rather than the whole key set. **This also removes an O(symbols × keys) term for ordinary within-cap questions** — about 10⁸ comparisons per route decision at 1024 keys on a 100k-symbol tree, up to three decisions per answer. Nothing is dropped, so no answer changes: the key set is a predicate over *every* content word, and discarding one could flip a question from the name-exact route to the conceptual one.
- **The question-sites block's two dedupes are linearized** the same way, same tokens in the same order. Its remaining per-token scan of the corpus cannot be hashed away, so it is bounded: `kMaxQuestionTokens = 128` tokens are looked up, in question order. The bound is **not** the BM25 term cap, which prices one tf row inside an allocation it already bounds, where a token here prices a scan of every indexed byte; 128 is about four times what the block can ever print (its own 1,000 B holds roughly 34 entries) and about twelve times the longest real task on record.
- **The cut is disclosed and can change the answer**, so it says so rather than appearing as a shorter list: a `qs_cut` note carries the question's real candidate-word total and states plainly that what follows is no complete account of where its words occur. The block is emitted even when the cap leaves nothing to show, because an empty block would otherwise read as "this question names nothing in the corpus" — a zero means none found, never none exists.

The gate that caught this was itself the fix's first half. `forblowupcheck`'s arm E1 was `wall <= 10s` on one run, which went red on a loaded CI runner and green on a quiet one while a real quadratic sat underneath it. E1 is now a **peak-memory ratio** against the at-cap run and E2 a **wall ratio**, both bounded relative to a second measurement taken on the same box seconds apart, so load cancels instead of deciding; E3 drives the same comparators with the historical 5.2 GB blow-up and with an honest pair, so neither arm can be inert and neither bar can be too tight to pass. The verdict arrived through counters, not clocks — the host was between load 12 and 55 throughout.
