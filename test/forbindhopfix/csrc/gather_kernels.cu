#include <torch/all.h>

// one block per cache row
__global__ void paged_gather_kernel(float* out, const float* cache, int cols) {
  for (int c = threadIdx.x; c < cols; c += blockDim.x) out[blockIdx.x * cols + c] = cache[blockIdx.x * cols + c];
}

void paged_gather(torch::Tensor& out, torch::Tensor& cache) {
  const int rows = cache.size(0), cols = cache.size(1);
  paged_gather_kernel<<<rows, 256>>>(out.data_ptr<float>(), cache.data_ptr<float>(), cols);
}
