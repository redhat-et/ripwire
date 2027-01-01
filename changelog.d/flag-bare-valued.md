### Fixed — a valued flag typed without its value says what it needs, not "unknown flag"

`ripwire . --callers` answered `unknown flag '--callers'`, as if the flag did not exist. A valued flag typed bare is now read
as that flag with an empty value, so it gets the refusal its `--X=` spelling already prints
(`ripwire: --callers= is empty — it needs a symbol name, e.g. --callers=parseArgs`), exit 1 as before. Flags that are
legitimately both bare and valued (`--html`, `--dmm`, `--situ`, `--quality-delta`, `--zoom` and the rest) are unchanged.
Gate: `test/didyoumeancheck.sh` (F1) types every valued spelling bare.
