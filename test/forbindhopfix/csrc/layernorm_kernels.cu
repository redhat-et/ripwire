#include <torch/all.h>

// one thread per row, double accumulator: out = x * rsqrt(mean(x^2) + eps)
__global__ void fused_rms_norm_kernel(float* out, const float* x, long nRows, int width, float eps) {
  const long r = blockIdx.x * (long)blockDim.x + threadIdx.x;
  if (r >= nRows) return;
  double meanSq = 0.0;
  for (int k = 0; k < width; ++k) meanSq += double(x[r * width + k]) * x[r * width + k] / width;
  for (int k = 0; k < width; ++k) out[r * width + k] = x[r * width + k] / sqrtf(float(meanSq) + eps);
}

void fused_rms_norm(torch::Tensor& out, torch::Tensor& x, double eps) {
  const long nRows = x.numel() / x.size(-1);
  fused_rms_norm_kernel<<<(nRows + 63) / 64, 64>>>(out.data_ptr<float>(), x.data_ptr<float>(), nRows, int(x.size(-1)), float(eps));
}
