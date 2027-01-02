from typing import Protocol


class Drawable(Protocol):
    def draw(self) -> str: ...

    def area(self) -> float: ...


class Circle:
    def draw(self) -> str:
        return "c"

    def area(self) -> float:
        return 1.0


class Square(Drawable):
    def draw(self) -> str:
        return "s"

    def area(self) -> float:
        return 2.0


class HalfShape:
    def draw(self) -> str:
        return "h"


def render(d: Drawable) -> str:
    return d.draw()
