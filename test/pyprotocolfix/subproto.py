"""A Protocol extending an in-tree one has that one's methods too."""
from typing import Protocol, runtime_checkable

from shapes import Drawable


@runtime_checkable
class Solid(Drawable, Protocol):
    def volume(self) -> float: ...


class Cube:
    def draw(self) -> str:
        return "cube"

    def area(self) -> float:
        return 6.0

    def volume(self) -> float:
        return 1.0


class FlatVolume:
    def volume(self) -> float:
        return 0.0


class Foreign(Unknown, Protocol):
    def weigh(self) -> float: ...

    def tare(self) -> float: ...


class Scale:
    def weigh(self) -> float:
        return 1.0

    def tare(self) -> float:
        return 0.0


def fill(s: Solid) -> float:
    return s.volume()


def outline(s: Solid) -> str:
    return s.draw()


def measure(f: Foreign) -> float:
    return f.weigh()
