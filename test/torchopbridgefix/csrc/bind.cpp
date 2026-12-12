#include <torch/library.h>
#include "ops.h"

TORCH_LIBRARY_EXPAND(TORCH_EXTENSION_NAME, ops) {
  ops.def("my_norm(Tensor! out, Tensor x) -> ()");
  ops.impl("my_norm", torch::kCUDA, TORCH_BOX(&my_norm));
  ops.def("my_scale(Tensor x, float s) -> Tensor", &my_scale);
}
