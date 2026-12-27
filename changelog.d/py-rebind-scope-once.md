### Changed — Python indexing collects a function's `global`/`nonlocal` names once, not once per assignment

A cold index of vllm retires 14 % fewer instructions (615 G to 527 G, median of 5 runs against a placebo copy of the previous binary) with byte-identical output, and one Python function of 8,000 assignments, which took 32 s of CPU, now indexes in 0.16 s.
