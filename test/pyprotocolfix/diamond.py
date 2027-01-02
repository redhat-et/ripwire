"""Bases sharing an ancestor: Python looks a name up in the C3 order, the shared one after every class below it."""
from abc import ABC, abstractmethod
from typing import Protocol


class Panel(Protocol):
    def show_panel(self) -> str: ...

    def size_of(self) -> int: ...


class PanelRoot:
    def show_panel(self) -> str:
        return "root"


class LeftPanel(PanelRoot):
    pass


class RightPanel(PanelRoot):
    def show_panel(self) -> str:
        return "right"


class Diamond(LeftPanel, RightPanel):   # runs RightPanel.show_panel
    def size_of(self) -> int:
        return 1


class AbstractPanel(ABC):
    @abstractmethod
    def show_panel(self) -> str: ...

    @abstractmethod
    def size_of(self) -> int: ...


class ShowMixin(AbstractPanel):
    def show_panel(self) -> str:
        return "mixin"


class SizeMixin(AbstractPanel):
    def size_of(self) -> int:
        return 2


class MixedPanel(ShowMixin, SizeMixin):   # size_of is SizeMixin's, not the abstract one
    pass


class Sized:
    def size_of(self) -> int:
        return 3


class SizedFirst(Sized, Elsewhere):
    def show_panel(self) -> str:
        return "Sized binds size_of before Elsewhere can"


# near misses
class ElsewhereFirst(Elsewhere, Sized):
    def show_panel(self) -> str:
        return "Elsewhere may bind size_of"


class SubSized(Sized):
    pass


class NoOrder(Sized, SubSized):   # a TypeError when it runs: no order holds
    def show_panel(self) -> str:
        return "never built"


def show_it(p: Panel) -> str:
    return p.show_panel()
