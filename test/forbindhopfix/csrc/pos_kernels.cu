#include <torch/all.h>

// rotate each (even, odd) pair of q by the position's angle
__global__ void rope_kernel(float* q, const long* pos, int dim) {
  const int i = threadIdx.x * 2;
  const float a = pos[blockIdx.x] * 1e-4f * i;
  float* row = q + blockIdx.x * dim;
  const float x = row[i], y = row[i + 1];
  row[i] = x * cosf(a) - y * sinf(a);
  row[i + 1] = x * sinf(a) + y * cosf(a);
}

void launch_rope_kernel(torch::Tensor& q, torch::Tensor& pos) {
  const int tokens = q.size(0), dim = q.size(1);
  rope_kernel<<<tokens, dim / 2>>>(q.data_ptr<float>(), pos.data_ptr<long>(), dim);
}
