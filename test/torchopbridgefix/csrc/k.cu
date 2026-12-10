#include <torch/all.h>

// one block per row: out = x / rms(x)
__global__ void my_norm_kernel(float* out, const float* x, int cols) {
  const float* row = x + blockIdx.x * cols;
  float sumSq = 0.f;
  for (int c = threadIdx.x; c < cols; c += blockDim.x) sumSq += row[c] * row[c];
  const float inv = rsqrtf(sumSq / cols + 1e-6f);
  for (int c = threadIdx.x; c < cols; c += blockDim.x) out[blockIdx.x * cols + c] = row[c] * inv;
}

void my_norm(torch::Tensor& out, torch::Tensor& x) {
  const int rows = x.size(0), cols = x.size(1);
  my_norm_kernel<<<rows, 256>>>(out.data_ptr<float>(), x.data_ptr<float>(), cols);
}

// grid-stride scale in place
__global__ void my_scale_kernel(float* x, float s, long n) {
  for (long i = blockIdx.x * (long)blockDim.x + threadIdx.x; i < n; i += (long)gridDim.x * blockDim.x) x[i] *= s;
}

torch::Tensor my_scale(torch::Tensor x, double s) {
  my_scale_kernel<<<64, 256>>>(x.data_ptr<float>(), static_cast<float>(s), x.numel());
  return x;
}
