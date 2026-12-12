import torch


def call_alpha(x):
    return torch.ops.demo.step(x)
