import torch

def run(x):
    return torch.ops._C.gather(x)
