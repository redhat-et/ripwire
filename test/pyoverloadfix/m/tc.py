from typing import TYPE_CHECKING, overload

if TYPE_CHECKING:

    @overload
    def h(x: int) -> int: ...

    @overload
    def h(x: str) -> str: ...
