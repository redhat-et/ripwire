"""A reader that asks the proxy module for one setting."""

import proxy


def read_proxy(name):
    """Read one setting through the proxy module's dynamic attribute path."""
    return getattr(proxy, name)
