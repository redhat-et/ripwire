#include <torch/all.h>

__global__ void my_norm_kernel(float* out, const float* x, int n) {
  int i = blockIdx.x * blockDim.x + threadIdx.x;
  if (i < n) out[i] = x[i];
}

void my_norm(torch::Tensor& out, torch::Tensor& x) {
  int n = x.numel();
  my_norm_kernel<<<(n + 255) / 256, 256>>>(out.data_ptr<float>(), x.data_ptr<float>(), n);
}

__global__ void my_scale_kernel(float* x, float s, int n) {
  int i = blockIdx.x * blockDim.x + threadIdx.x;
  if (i < n) x[i] *= s;
}

torch::Tensor my_scale(torch::Tensor x, double s) {
  int n = x.numel();
  my_scale_kernel<<<(n + 255) / 256, 256>>>(x.data_ptr<float>(), (float)s, n);
  return x;
}
