import torch


def my_norm(x):
    torch.ops._C.my_norm(x)


def my_add(x):
    torch.ops._C.my_add(x)
