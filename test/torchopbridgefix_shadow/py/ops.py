import torch


def call_module(x):
    # the module-level `import torch`: the op's registration pins the call
    return torch.ops.demo.step(x)


def shadow_param(torch, x):
    # CR #1023: `torch` is this def's parameter, any object with an `ops` attribute
    return torch.ops.demo.step(x)


def shadow_local(x):
    torch = load_backend()
    return torch.ops.demo.step(x)


def outer(torch):
    def shadow_closure(x):
        # the enclosing def's parameter, read by closure
        return torch.ops.demo.step(x)

    return shadow_closure


def local_import(x):
    # a def-local `import torch` binds the module: pinned like the module-level import
    import torch

    return torch.ops.demo.step(x)


def shadow_kept(torch, x):
    # no Python def or method is named scale: the ladder finds nothing, so the hedged FFI edge to the registration stays
    return torch.ops.demo.scale(x)


def load_backend():
    return None
