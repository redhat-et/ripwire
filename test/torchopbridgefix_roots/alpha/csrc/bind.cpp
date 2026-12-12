#include <torch/library.h>

at::Tensor step_alpha(const at::Tensor& x) {
  return x;
}

TORCH_LIBRARY(demo, m) {
  m.def("step(Tensor x) -> Tensor", &step_alpha);
}
