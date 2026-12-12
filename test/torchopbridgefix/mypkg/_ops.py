import torch


def my_norm(out, x):
    torch.ops._C.my_norm(out, x)


def my_scale(x, s):
    return torch.ops._C.my_scale.default(x, s)
