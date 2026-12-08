#include <torch/all.h>

// the CPU build's paged gather: copy each block of the cache row by row
void paged_gather(torch::Tensor& out, torch::Tensor& cache) {
  const long rows = cache.size(0);
  for (long r = 0; r < rows; ++r) {
    out[r].copy_(cache[r]);
  }
}
