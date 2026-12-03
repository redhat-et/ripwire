"""A reader that asks the config box for one setting."""

from config import ConfigBox


def read_frozen(given):
    """Read the effective frozen setting out of a config box."""
    return ConfigBox(given).frozen
