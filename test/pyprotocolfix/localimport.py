"""An import inside a function binds that function's name, not the module's: Conn's base is asyncio's Protocol."""
from asyncio import Protocol


class Conn(Protocol):
    def open_conn(self) -> None:
        pass

    def shut_conn(self) -> None:
        pass


class OtherConn:
    def open_conn(self) -> None:
        pass

    def shut_conn(self) -> None:
        pass


def typed() -> object:
    from typing import Protocol

    return Protocol


def use_conn(c: Conn) -> None:
    c.open_conn()
