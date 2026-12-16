if False:
    from .impl import render_cg


def __getattr__(name):
    return print
