### Added — `--edit-check` and `--situ` name a kernel's backend siblings (the same op in another GPU/CPU backend)

ML repositories implement one op several times: a CUDA kernel, a Metal kernel and a CPU reference. An edit to one said
nothing about the others, because no call, include or clone edge joins them. `--edit-check` on a function definition
in a backend file (`.cu`/`.cuh`/`.hip`/`.metal`, or the nearest directory named cuda, hip, rocm, metal, sycl, vulkan,
opencl or cpu, including `ggml-cuda`-style names) now adds `siblings=` on the root and one `<sibling backend= sym= p=
via=>` row per match (at most 8). `--situ` prints the same rows as a block before the blast radius. A pair always
contains a GPU kernel (`__global__`, `[[kernel]]`, `kernel void` or `__kernel` in the declaration text). `via="name"`
means the op names agree once prefixes such as `kernel_` and suffixes such as `_f32` or `_kernel` are removed.
`via="stem"` means the kernel's file stem matches the other backend's file. These rows are hints: the match uses names
and paths only and is not traced. A tree with no such pair gets no new bytes on any verb.
