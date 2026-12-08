#include <torch/all.h>

// one block per row: out = x / rms(x)
__global__ void fused_rms_norm_kernel(float* out, const float* x, int cols, float eps) {
  const float* row = x + blockIdx.x * cols;
  float sumSq = 0.f;
  for (int c = threadIdx.x; c < cols; c += blockDim.x) sumSq += row[c] * row[c];
  const float inv = rsqrtf(sumSq / cols + eps);
  for (int c = threadIdx.x; c < cols; c += blockDim.x) out[blockIdx.x * cols + c] = row[c] * inv;
}

void fused_rms_norm(torch::Tensor& out, torch::Tensor& x, double eps) {
  const int rows = x.size(0), cols = x.size(1);
  fused_rms_norm_kernel<<<rows, 256>>>(out.data_ptr<float>(), x.data_ptr<float>(), cols, static_cast<float>(eps));
}
