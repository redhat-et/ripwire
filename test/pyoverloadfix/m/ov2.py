import typing


@typing.overload
def g(x: int) -> int: ...


@typing.overload
def g(x: str) -> str: ...


def g(x):
    return x
