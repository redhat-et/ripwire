#include <torch/library.h>

at::Tensor step2_kernel(const at::Tensor& x) {
  return x;
}

TORCH_LIBRARY(demo2, m) {
  m.def("step2(Tensor x) -> Tensor", &step2_kernel);
}
