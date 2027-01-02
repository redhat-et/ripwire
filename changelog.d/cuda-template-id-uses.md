### Fixed — C++/CUDA functions named as template-ids, qualified names or template arguments are value uses

A kernel or callback written as `&kern<T>`, `kern<T>`, `ns::kern<T>`, `&ns::f`, a static member `Cls::f`, through a
namespace alias (`namespace kk = a::b; kk::kern<T>`) or as a template argument (`launch<kernFn>( … )`,
`Dispatch<&kernFn>`) now leaves a value use, so `--uses` lists it and `--safe-delete` no longer reads
`risk="none-found"` for it. Where the name could mean something else, no use is counted:

- A qualified name reaches a namespace function only when the whole written qualifier names that function's
  namespace: after a leading `::`, relative to a scope enclosing the use, or through a `using namespace` of the same
  file. The function's namespace is read from its file's braces; when they cannot be read (unbalanced, or a macro
  may open a scope), no use is counted.
- A namespace alias declared in a block counts only inside that block. One declared in a namespace counts inside
  that namespace, or where the file has a `using namespace` naming it. One declared at file scope counts after it.
- A lone name written as a template argument counts no use when it is a template parameter, when the tree declares
  a class, struct, enum, alias or typedef of that name, or when the template is one of `std::make_unique`,
  `make_shared`, `allocate_shared`, `make_unique_for_overwrite`, `make_shared_for_overwrite`, `declval`, `any_cast`,
  `bit_cast`, `get`, `get_if` or `holds_alternative`.
- A `std::` qualified name without `&` counts no use, also when it is written through a namespace alias.

On vLLM's `csrc/`, kernels reading none-found went from 49 to 10. Nine are named only inside macro bodies, by
generated code, or from an unindexed `.hip` file; the tenth, `MarlinDefault`, is read as a plain identifier, which
`--safe-delete` does not count on this branch (the CU-2 fix).
