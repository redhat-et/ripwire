### Fixed — The grammar sweep respects the SystemVerilog build option

`test/fuzz/run.sh` skips SystemVerilog when CMake disables it, even if an old executable
remains in the build directory. `--list BUILD_DIR` shows the selection for that build.
Plain `--list` still shows every registered grammar. A missing enabled executable still fails the sweep.
