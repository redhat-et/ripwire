"""A reader that asks the settings module for one setting."""

import tables


def read_setting(name):
    """Read one setting out of the tables module."""
    return getattr(tables, name)
