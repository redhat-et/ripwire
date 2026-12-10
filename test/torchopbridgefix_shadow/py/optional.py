try:
    import torch
except ImportError:
    torch = None


def guarded_step(x):
    # a module-scope fallback binding of torch is still the module-level name: pinned
    return torch.ops.demo.step(x)
