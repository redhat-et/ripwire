### Fixed — `--pack-task`, MCP `explore` and `pack_task` say when the learned rerank or stage 2 reordered their ranking

The task bundle ranks through the same lens as `--for`, so the learned rerank (`RIPWIRE_LTR=0` off) and stage 2
(`RIPWIRE_STAGE2=0` off) reorder it too, but their notes rode the bundle's legend comment, which the compact dialect (the
bundle's default) strips: the answer changed with neither note and no switch named. Each note is now its own data comment
after the legend, as the path-from clause already was: `<!-- [learned rerank: …] [stage 2: …] -->`, present only when a
reorder moved a row. With both switches off the bundle is byte-identical to before. MCP `for` already carried both.
Gate: `test/packreordercheck.sh`.
