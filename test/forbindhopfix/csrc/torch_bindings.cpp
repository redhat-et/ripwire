#include <torch/library.h>
#include "ops.h"

TORCH_LIBRARY_EXPAND(TORCH_EXTENSION_NAME, ops) {
  ops.def("fused_rms_norm(Tensor! out, Tensor x, float eps) -> ()");
  ops.impl("fused_rms_norm", torch::kCUDA, TORCH_BOX(&fused_rms_norm));
  ops.def("rotary_apply(Tensor! q, Tensor pos) -> ()");
  ops.impl("rotary_apply", torch::kCUDA, &launch_rope_kernel);
  ops.def("paged_gather(Tensor! out, Tensor cache) -> ()");
  ops.impl("paged_gather", torch::kCUDA, &paged_gather);
}
