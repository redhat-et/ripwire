import torch

from pkg import custom_ops


class RMSNormLayer:
    def __init__(self, eps=1e-6):
        self.eps = eps

    def forward(self, x):
        out = torch.empty_like(x)
        custom_ops.fused_rms_norm(out, x, self.eps)
        return out


class RotaryLayer:
    def forward(self, q, pos):
        custom_ops.rotary_apply(q, pos)
        return q


class BlockReader:
    def read(self, cache):
        out = torch.empty_like(cache)
        custom_ops.gather_blocks(out, cache)
        return out
