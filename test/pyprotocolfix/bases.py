"""Methods a class holds through its in-tree bases."""
from shapes import Circle, Drawable
from stores import MemStore


class HasArea:
    def area(self) -> float:
        return 3.0


class Ring(HasArea):
    def draw(self) -> str:
        return "ring"


class LoudRing(Ring):
    pass


class OutsideRing(UnknownBase):
    def draw(self) -> str:
        return "outside"


class SubSquare(Drawable):
    def draw(self) -> str:
        return "sub"


def paint(d: Drawable) -> str:
    return d.draw()


class Frame:
    def __init__(self, shape: Drawable) -> None:
        self.shape: Drawable = shape

    def show(self) -> str:
        return self.shape.draw()


class Echo(Drawable):
    def replay(self) -> str:
        return super().draw()


def unbound(c: Circle) -> str:
    return Drawable.draw(c)
