#include <torch/library.h>
namespace vllm {
void gather(int x);
TORCH_LIBRARY(_C, ops) {
  ops.def("gather(Tensor x) -> ()", &gather);
}
}
