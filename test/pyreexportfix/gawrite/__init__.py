from .impl import render_gw
from .impl import other_gw


def __getattr__(name):
    raise AttributeError(name)


def _patch():
    # a `globals()` write may rebind a name the module binds, so __getattr__ tolerance must not admit this file
    globals()["render_gw"] = other_gw
