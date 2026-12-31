### Fixed — C++/CUDA functions named as template-ids, qualified names or template arguments are value uses

A kernel or callback written as `&kern<T>`, `kern<T>`, `ns::kern<T>`, `&ns::f`, a static member `Cls::f`, through a
namespace alias (`namespace kk = a::b; kk::kern<T>`) or as a template argument (`launch<kernFn>( … )`,
`Dispatch<&kernFn>`) now leaves a value use, so `--uses` lists it and `--safe-delete` no longer reads
`risk="none-found"` for it. On vLLM's `csrc/`, kernels reading none-found went from 49 to 10 (the ten are named only
inside macro bodies, by generated code, or from an unindexed `.hip` file).
