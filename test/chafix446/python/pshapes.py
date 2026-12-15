import collections
from typing import Generic, TypeVar

import pkg.mod
from pbase import PBase, PMeta

T = TypeVar("T")
bases = (PBase,)


class PA(PBase):
    pass


class PB(pkg.mod.PDeep):
    pass


class PC(Generic[T], PBase):
    pass


class PD(PBase, metaclass=PMeta):
    pass


class PE(collections.namedtuple("PE", "x")):
    pass


class PF(*bases):
    pass


class PG(
    PBase,  # a comment between two bases
    pkg.mod.PDeep,
):
    pass


class POuter:
    class PNested(PBase):
        pass


def pfactory():
    class PLocal(PBase):
        pass

    return PLocal
