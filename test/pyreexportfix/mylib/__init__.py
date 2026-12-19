from .templating import render_template


def __getattr__(name):
    # PEP 562, the shape click/__init__.py has (a deprecated `__version__`): consulted only for a name the module does NOT bind,
    # so it never answers `mylib.render_template`, which the from-import above binds
    if name == "__version__":
        return "1.0"
    raise AttributeError(name)
