#include <torch/all.h>

// one thread per element of the flattened cache
__global__ void paged_gather_kernel(float* out, const float* cache, long total) {
  const long i = blockIdx.x * 128L + threadIdx.x; if (i < total) { out[i] = cache[i]; }
}

void paged_gather(torch::Tensor& out, torch::Tensor& cache) {
  const long total = cache.numel();
  paged_gather_kernel<<<(total + 127) / 128, 128>>>(out.data_ptr<float>(), cache.data_ptr<float>(), total);
}
