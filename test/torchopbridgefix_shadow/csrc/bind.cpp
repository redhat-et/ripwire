#include <torch/library.h>

at::Tensor step_kernel(const at::Tensor& x) {
  return x;
}

at::Tensor scale_kernel(const at::Tensor& x) {
  return x;
}

TORCH_LIBRARY(demo, m) {
  m.def("step(Tensor x) -> Tensor", &step_kernel);
  m.def("scale(Tensor x) -> Tensor", &scale_kernel);
}
