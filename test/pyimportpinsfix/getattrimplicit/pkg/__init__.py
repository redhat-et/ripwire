from importlib import import_module


def __getattr__(name):
    if name in ("_o" "ps", "zz"):
        return import_module("pkg._real")
    raise AttributeError(name)
