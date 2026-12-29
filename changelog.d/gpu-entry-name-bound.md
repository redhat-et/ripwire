### Fixed — a GPU entry point loaded by a name string no longer reads `risk="none-found"`

`--safe-delete`, `--callers` and `--uses` on a CUDA `__global__` kernel or a Metal `kernel`/`vertex`/`fragment` function now carry `name_bound="1"`, and `--uses`/`--safe-delete` count each string literal in an indexed file whose whole text is the function's name (Swift `makeFunction(name: "blurKernel")`, ObjC `newFunctionWithName:@"…"`, `cuModuleGetFunction(&f, m, "…")`) as a `role="string"` use, so such a shader reads `risk="uses-exist"` instead of `none-found`. Gate: `test/gpunameboundcheck.sh`.
