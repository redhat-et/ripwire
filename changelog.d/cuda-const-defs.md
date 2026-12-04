### Fixed — `--defs` treats an uninitialised CUDA `__constant__` variable as a definition

A module-scope `__constant__ SimParams cudaParams;` owns its storage (the host fills it with `cudaMemcpyToSymbol`), but
`--defs` printed it as `decl_only="1"`, a declaration with no definition behind it. On NVIDIA/cuda-samples that was every
`--defs=cudaParams` and `--defs=c_Kernel` row. Such a variable, and an indexed `__device__` or `__managed__` table, is now a
definition. `extern __constant__` (the `-rdc` shape) stays a declaration. Only CUDA rows change: `--defs` and `--for` on
ripwire's own tree and the tmux map are byte-identical. The `in=` count on these rows still counts callers only, so a
variable reads `in="0"`; `--uses` lists its readers. Gate: test/cudacheck.sh (7c).
