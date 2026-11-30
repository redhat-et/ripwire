"""A proxy module whose __getattr__ is a VARIABLE, not a definition (django's new_method_proxy shape)."""

from functools import partial

TARGET = {"a": 1}

__getattr__ = partial(dict.__getitem__, TARGET)
