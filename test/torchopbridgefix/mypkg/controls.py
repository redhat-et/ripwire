import torch


def add_control(a, b):
    return torch.ops.aten.add(a, b)


def other_ns_control(out, x):
    torch.ops.other_ns.my_norm(out, x)
