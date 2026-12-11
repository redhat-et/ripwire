#include <torch/library.h>

void paged_gather(torch::Tensor& out, torch::Tensor& cache);

TORCH_LIBRARY_EXPAND(TORCH_EXTENSION_NAME, ops) {
  ops.def("paged_gather(Tensor! out, Tensor cache) -> ()");
  ops.impl("paged_gather", torch::kCPU, &paged_gather);
}
