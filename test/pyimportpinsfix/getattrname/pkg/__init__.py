from importlib import import_module

MODULE_ATTRS = {
    "_ops": "pkg._real",
}


def __getattr__(name):
    if name in MODULE_ATTRS:
        return import_module(MODULE_ATTRS[name])
    raise AttributeError(name)
