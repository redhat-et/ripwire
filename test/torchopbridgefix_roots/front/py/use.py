import torch


def call_front(x):
    return torch.ops.demo2.step2(x)
