#pragma once
#include <torch/all.h>

void fused_rms_norm(torch::Tensor& out, torch::Tensor& x, double eps);
void launch_rope_kernel(torch::Tensor& q, torch::Tensor& pos);
void paged_gather(torch::Tensor& out, torch::Tensor& cache);
