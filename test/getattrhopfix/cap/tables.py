"""A settings module whose lookup walks six same-file tables in order."""

ALPHA = {"a": 1}
BRAVO = {"b": 2}
CHARLIE = {"c": 3}
DELTA = {"d": 4}
ECHO = {"e": 5}
FOXTROT = {"f": 6}


def __getattr__(name):
    """Return one setting by walking every table this module defines."""
    for table in (ALPHA, BRAVO, CHARLIE, DELTA, ECHO, FOXTROT):
        if name in table:
            return table[name]
    raise AttributeError(name)
