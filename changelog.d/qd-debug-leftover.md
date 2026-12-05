### Added — `--quality-delta` placeholder facet `debug-leftover`: a debug print the change added

A facet of the placeholder kind (the kind set stays fourteen). A native ad-hoc print the change ADDED as a code line — Python `print(`, `console.log(`/`debug(`,
Go `fmt.Println(`, Rust `dbg!(`/`println!(`, Java `System.out.println(`, Kotlin/Swift/Dart/Lua `print(`, C# `Console.WriteLine(`,
PHP `var_dump(`, Ruby `p`/`pp`/`puts`, Elixir `IO.inspect(`, `NSLog(`, `debugger`; C/C++ `printf`/`std::cerr` only with a
debug word in the line — is counted in the symbol's placeholder count, and its row carries `facet="debug-leftover"`; like
every placeholder row it never gates (sev="minor" on a symbol that existed). Not counted: tests, vendored code (`vendor/`, `third_party/`, `node_modules/`), CLI, script, tool,
example and doc directories, an entry-point file (`main.*`, `__main__`, `manage.py`, `setup.py`), a function whose name says
it outputs (log, print, dump, report, usage...), a print under a verbosity/debug/quiet switch, a Ruby local named `p`/`pp`
under an operator, file scope, and Bash. A row needs the placeholder total to grow. Precision on kubernetes history (the only corpus here
with history), non-vendored fires: 16/16 (Wilson 95% [0.81, 1.00]); the vendored exclusion came from that read (62 of 78
fires inside vendor/ were the vendored program's output). After arXiv:2610.11041.

Scheme moves: the ingest cache kCacheVersion 59 -> 60 (the construct hits gain the debug-print tag) and the qsnap blob
kQSnapCacheScheme 48 -> 49 (placeholderBySym now counts the prints; the Snapshot gains debugBySym, that part of the count,
and its known byte); a `--quality-baseline` sidecar written before the facet carries no `dbgon` line and is compared without
the prints, so no existing print reads as added. Gate: test/qddebugleftovercheck.sh.
