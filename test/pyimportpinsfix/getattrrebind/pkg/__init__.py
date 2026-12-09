from importlib import import_module


def __getattr__(name):
    name = "_" + name.lstrip("_")
    if name == "_other":
        return import_module("pkg._real")
    raise AttributeError(name)
