"""How a result is consumed: the function's own `yield`, the annotation the file's imports bind."""
from collections.abc import Awaitable as Aw
from concurrent.futures import Future
from typing import Protocol


class Task(Protocol):
    async def run_task(self) -> int: ...

    async def stop_task(self) -> None: ...


class NestedTask:
    async def run_task(self) -> int:
        def ticks():
            yield 1

        async def later():
            yield 2

        return sum(ticks())

    async def stop_task(self) -> None:
        pass


class AliasTask:
    def run_task(self) -> Aw[int]:
        return self._run()

    def stop_task(self) -> "Aw[None]":
        return self._run()

    async def _run(self) -> int:
        return 1


# near misses
class ThreadTask:
    def run_task(self) -> Future[int]:
        return Future()

    def stop_task(self) -> Future[None]:
        return Future()


class StreamTask:
    async def run_task(self):
        if True:
            yield 1

    async def stop_task(self) -> None:
        pass


async def run_all(t: Task) -> int:
    return await t.run_task()
