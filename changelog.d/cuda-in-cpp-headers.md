### Fixed — a CUDA launch inside a `.h`/`.hpp` header is now a call edge

A CUDA library keeps many kernels and their launchers in C++-spelled headers. Those headers rode the C++ grammar, which
has no `kernel<<<grid, block>>>( args )` node, so the launch produced no call reference: on cutlass, `--callers=dequantize_kernel`
answered 0 against `mixed_dtype_utils.hpp`'s launch. A `.h`/`.hpp`/`.hh`/`.hxx` file whose live code carries `__global__`,
`__device__`, `__shared__` or a `<<<` launch now parses under the CUDA grammar. Mentions in comments and string literals,
an `operator<<<T>` specialization and a conflict marker do not count. The file keeps its C++ language, so name resolution
and every cross-language rule are unchanged. `RIPWIRE_STATS=1` prints `cuda-header-reroute parsed=N` when any header took
this route. A tree with no such header produces byte-identical output.
