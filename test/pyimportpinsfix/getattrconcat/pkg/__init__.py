from importlib import import_module


def __getattr__(name):
    if name in ("_ops_real"):
        return import_module("pkg._real")
    raise AttributeError(name)
