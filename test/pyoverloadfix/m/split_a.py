from typing import overload


@overload
def k(x: int) -> int: ...


@overload
def k(x: str) -> str: ...
