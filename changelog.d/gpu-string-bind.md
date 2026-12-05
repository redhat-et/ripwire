### Added — `--callers`, `--callees`, `--impact` and `--path` show a hedged row for a GPU kernel the host binds by its string name

Metal (and any string-dispatched shader API) has no call from host to kernel: the host builds the kernel's name as a string
(`snprintf( base, 256, "kernel_norm_%s", t )`, a literal passed to `newFunctionWithName:` or a `get_kernel` wrapper) and
the shader exports it with `[[host_name("kernel_norm_f32")]]`, an instantiation macro or the kernel function's own name.
`--callers` of such a kernel answered zero with no row (llama.cpp: 146 of 146 Metal kernels). A C/C++/Objective-C text
scan now records both sides, and the existing hedged forms carry them: `<pd in= p= pattern=>` under `pattern_dispatch=N`
on `--callers`/`--callees`/`--impact`/`--safe-delete`, `via="name-key" cands=K` on `--path`/`--impact`. A site must sit in
the kernel file's directory or an ancestor; a template is listed when a string literal of its own function fills a hole,
else the template writing the most literal characters. Never an edge: `count=`, `reaches=`, the map and its ranking do not
move (30 of 30 outputs byte-identical on envoy, django, llama.cpp and mlx). Measured: llama.cpp kernels with a hedged row
0 -> 146 of 146; mlx 0 -> 62 of 168 (72 build their names piecewise and stay none-found). A hand check of 22 llama.cpp rows
found 19 right; the 3 wrong ones sit beside the right row. Only a file that mentions `host_name`, `kernel`, Metal or `MTL`
is scanned. Gate: test/gpustringbindcheck.sh.
