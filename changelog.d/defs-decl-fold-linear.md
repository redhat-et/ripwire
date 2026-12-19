### Fixed — `--defs` on a name defined in many copies of one large C file no longer re-lexes the file per declaration pair

When a name binds C/C++ prototypes and definitions spread over many files, the declaration fold behind `--defs` (and
every verb that groups definitions: `--callers`, `--callees`, `--impact`, `--edit-check`) tested each (declaration,
definition) pair and re-read the declaration's scope chain by lexing its whole file each time: pairs x file bytes. On
cesanta/mongoose at 05e5533, where `mongoose.c` is amalgamated into 107 example directories, one warm
`--defs=mongoose.c:A,…` call of 16 names took 235-241 s; it now takes 2.2 s. Each file's scope chains are read once per
answer (the one-pass index the argument-type overload pick already used), the fold and its untied-prototype pass share
those reads, and the brace lexer no longer copies its pending scope labels on every punctuation byte. Output is
byte-identical (stdout, stderr and exit status compared on 14 `--defs`/`--callers` and 7 `--edit-check` calls across
jq, tmux, htop, libzmq, ninja, ripwire and two mongoose checkouts). What it does NOT change: each name with prototypes
still lexes its files once, so a 16-name call over 107 copies still costs about two seconds.
`test/defsdeclfoldlinearcheck.sh` counts lexer passes and bytes (`RIPWIRE_TEST_BRACE_LEX_COUNTERS=1`, test-only) and
requires 4x the copies to cost at most 8x; the unfixed fold cost 12.8-14.3x.
