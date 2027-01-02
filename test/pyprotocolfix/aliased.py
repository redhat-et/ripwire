"""Protocol under another name."""
from typing import Protocol as P


class Sink(P):
    def push(self, x: int) -> None: ...

    def flush_all(self) -> None: ...


class FileSink:
    def push(self, x: int) -> None:
        pass

    def flush_all(self) -> None:
        pass


def feed(s: Sink) -> None:
    s.push(1)
