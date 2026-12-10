#pragma once
#include <torch/all.h>

void my_norm(torch::Tensor& out, torch::Tensor& x);
torch::Tensor my_scale(torch::Tensor x, double s);
