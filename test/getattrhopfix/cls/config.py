"""A config box whose missing settings fall back to a module-level default table."""

DEFAULTS = {"frozen": False, "strict": True}


class ConfigBox:
    """Config with a layered lookup: the given dict, then DEFAULTS."""

    def __init__(self, given):
        self.given = given

    def __getattr__(self, name):
        """Return one setting: the given dict first, then the default table."""
        try:
            return self.given[name]
        except KeyError:
            return DEFAULTS[name]
