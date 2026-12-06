### Added — `--format=lines`: one line per result for the ten row verbs

`--format=lines` re-encodes the finished answer of --for, --callers/--callees, --defs, --impact, --uses, --grep,
--exemplar, --quality-delta, --test-gate and --expand as one record per result row, `LOC SYM ROLE [k=v …] [| TEXT]`,
with LOC as `path:L-E` wherever the page or the index knows the end. The answer's facts ride a `#VERB` header line and
its follow-up the last `#next` line, so paging, stop words and exit codes are the page's. Measured on this repo,
cpython and zulip (30 pages, one per verb per repo): a median 0.54x the page's bytes (0.16x-0.95x; 0.68x over the sum).
`--for` gains least (0.88-0.95x): its rows are already one-line. The default page is unchanged, byte for byte (gated on
all ten verbs on the three repos). It does not yet show that an agent spends fewer session tokens with it; that is a
separate measurement.
