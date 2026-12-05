### Changed — `--uses` lists a C/C++/CUDA function named as a value through a template-id, a qualified name or a cast

A function handed on as a value was a `role="value"` row only when written as a bare identifier. `auto kernel =
cu::binary_g<Op, In, Out>;`, `apply( ns::worker, 3 )`, `apply( Cls::make, 5 )`, `g = twice<int>;`, `apply( ::f, 6 )` and
`cudaLaunchKernel( (void*)kern, … )` were no reference of any kind, so `--uses` answered `count="0"` for a symbol whose
name stands in an expression and the "safe to change?" pair (`--impact` + `--uses`) was empty on both halves. Each is now
a `role="value"` row of `--uses` and a hedged `<vr>` row of `--callers`, the model Python, JS, Go, Rust and bare C names
already had. It is never a call edge: the call graph, the default map and `count=` on `--callers` do not move. A qualified
name resolves to the class's method when the repo defines a class of that name, else to the free functions of a namespace
of that name; a namespace alias, an external namespace, a same-named local, parameter or data member stay rowless
(floors, never a namesake). `--uses` counts rise on C++ corpora; no attribute is new. Gate: test/fnvaluecheck.sh.
