### Fixed — a file whose syntax tree nests past 65,535 levels no longer loses calls silently

A file such as a generated 70,000-term `foo(1) + 1 + …` expression answered `--callers=foo` count=0 with nothing
disclosed; ingest now rows such a file `--skipped why=extract-partial` and a callers answer for a name it spells is a floor.
