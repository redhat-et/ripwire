import torch


def fused_rms_norm(out, x, eps):
    torch.ops._C.fused_rms_norm(out, x, eps)


def rotary_apply(q, pos):
    torch.ops._C.rotary_apply(q, pos)


def gather_blocks(out, cache):
    torch.ops._C.paged_gather(out, cache)
