try:
    import fastpath
except (ImportError, AttributeError):
    fastpath = None


def __getattr__(name):
    if name == "legacy":
        return 42
    raise AttributeError(name)
