import torch

from mypkg import _ops as ops


class NormLayer:
    def forward(self, x):
        out = torch.empty_like(x)
        ops.my_norm(out, x)
        return ops.my_scale(out, 2.0)
