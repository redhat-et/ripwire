import textwrap

from pkg import textutil


def external(s):
    return textwrap.dedent(s)  # the stdlib's dedent: no use of pkg.textutil.dedent


def internal(s):
    return textutil.dedent(s)  # the in-tree module: a use
