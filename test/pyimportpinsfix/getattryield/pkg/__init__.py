def __getattr__(name):
    if name == "legacy":
        yield 42
    raise AttributeError(name)
