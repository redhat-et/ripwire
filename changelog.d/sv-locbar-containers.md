### Fixed — `--quality-delta` no longer judges SystemVerilog modules by the function length bar (opt-in grammar)

The 60-line function bar (`verbosity`) now judges SystemVerilog functions and tasks only, not modules, interfaces, programs, packages or classes: adding 30 lines to a 52-line module no longer blocks. A long task still gates. Other languages are unchanged (a C++ struct or Python class extent is still judged). Only builds with `-DRIPWIRE_GRAMMAR_SYSTEMVERILOG=ON` change. Gate: `test/svlocbarcheck.sh`.
