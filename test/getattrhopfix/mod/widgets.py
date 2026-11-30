"""Lazy widget package: a widget attribute is imported on demand."""

from importlib import import_module

from casing import name_to_path

_LAZY_CACHE = {}

__all__ = ["Button", "Switch"]


def __getattr__(widget_class):
    """Import the widget module on demand and cache the class."""
    try:
        return _LAZY_CACHE[widget_class]
    except KeyError:
        pass
    module = import_module("._" + name_to_path(widget_class))
    cls = getattr(module, widget_class)
    _LAZY_CACHE[widget_class] = cls
    return cls
