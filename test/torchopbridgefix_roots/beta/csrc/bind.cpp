#include <torch/library.h>

at::Tensor step_beta(const at::Tensor& x) {
  return x;
}

TORCH_LIBRARY(demo, m) {
  m.def("step(Tensor x) -> Tensor", &step_beta);
}
