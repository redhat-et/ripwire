### Changed — the parse pool sizes itself from free memory; a low --max-memory no longer cuts the parse

The parse pool now runs at most 8 workers and never more than free memory holds, so a busy machine needs no flag; output is byte-identical at any count. A --max-memory below the default now finishes on one worker instead of answering from a partial map. The default limit still stops a runaway.
