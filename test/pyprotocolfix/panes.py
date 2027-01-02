"""What a class body binds a name to, and which parameters a keyword reaches."""
import typing
from typing import Protocol

DEBUG = False


def final(fn):
    return property(fn)


class Pane(Protocol):
    def paint_pane(self) -> str: ...

    def resize(self, *, width: int) -> None: ...


class PlainPane:
    def paint_pane(self) -> str:
        return "plain"

    def resize(self, width: int) -> None:
        pass


class TypingFinalPane:
    @typing.final
    def paint_pane(self) -> str:
        return "final"

    def resize(self, *, width: int = 0) -> None:
        pass


class SpillPane:
    def paint_pane(self) -> str:
        return "spill"

    def resize(self, first: int = 0, /, **rest: int) -> None:
        pass


class DebugPane:
    def paint_pane(self) -> str:
        return "debug"

    def resize(self, *, width: int) -> None:
        pass

    if DEBUG:

        def dump(self) -> str:
            return self.paint_pane()


# near misses
class OwnFinalPane:
    @final
    def paint_pane(self) -> str:
        return "a property"

    def resize(self, *, width: int) -> None:
        pass


class BranchPane:
    def paint_pane(self) -> str:
        return "rebound below"

    def resize(self, *, width: int) -> None:
        pass

    if not DEBUG:
        paint_pane = None


class ChainPane:
    def paint_pane(self) -> str:
        return "rebound below"

    def resize(self, *, width: int) -> None:
        pass

    spare = paint_pane = None


class SlashPane:
    def paint_pane(self) -> str:
        return "slash"

    def resize(self, width: int, /) -> None:
        pass


class SlashSpillPane:
    def paint_pane(self) -> str:
        return "slash"

    def resize(self, width: int, /, **rest: int) -> None:
        pass


def show_pane(p: Pane) -> str:
    return p.paint_pane()
