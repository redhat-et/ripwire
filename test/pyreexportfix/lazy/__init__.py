def __getattr__(name):
    # PEP 562 provides the name dynamically: `lazy.render_lazy` is NOT bound by the module, so __getattr__ answers it and the
    # call must not be read as a re-export from impl (the answer is whatever __getattr__ returns)
    if name == "render_lazy":
        from .impl import render_lazy
        return render_lazy
    raise AttributeError(name)
