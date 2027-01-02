"""`async def` and a method returning an awaitable are one calling convention; a plain method is another."""
from collections.abc import AsyncIterator, Awaitable
from typing import Protocol, TypeVar

T = TypeVar("T", covariant=True)


class Feed(Protocol[T]):
    def events(self) -> AsyncIterator[T]: ...

    async def close_feed(self) -> None: ...


class LiveFeed:
    async def events(self):
        yield "live"

    def close_feed(self) -> Awaitable[None]:
        return self._close()

    async def _close(self) -> None:
        pass


class ListFeed:
    def events(self) -> list[str]:
        return []

    def close_feed(self) -> None:
        pass


async def follow(f: Feed[str]) -> None:
    async for e in f.events():
        print(e)
