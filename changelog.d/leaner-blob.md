### Changed — the parse cache is about a third of its size

The per-repository parse cache stores its rows in a compact encoding, the same one for every language. On openclaw (66,209 files) the cache blob went from 974.0 MB to 342.9 MB (-64.8 %). Every field reads back exactly, answers are byte-identical, and index and warm wall times and peaks moved within noise. A cache written by an older binary is rebuilt once (see the versions paragraph).
