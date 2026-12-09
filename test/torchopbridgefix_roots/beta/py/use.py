import torch


def call_beta(x):
    return torch.ops.demo.step(x)
