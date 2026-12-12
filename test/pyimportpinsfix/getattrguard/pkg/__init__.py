import importlib


def __getattr__(name):
    if name == "_ops":
        return importlib.import_module("pkg._real")
    raise AttributeError(name)
