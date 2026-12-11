def __getattr__(name):
    if name == "legacy":
        return 42
    raise AttributeError(name)


__getattr__ = lambda key: object()
