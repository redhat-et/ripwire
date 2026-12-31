"""Protocols whose members the reader cannot list as plain methods, and classes that are no Protocol at all."""
import asyncio
from abc import ABC, abstractmethod
from typing import Protocol


class Single(Protocol):
    def close(self) -> None: ...


class File:
    def close(self) -> None:
        pass


class WithProperty(Protocol):
    @property
    def name(self) -> str: ...

    def rename(self, to: str) -> None: ...

    def move(self, to: str) -> None: ...


class WithAttribute(Protocol):
    size: int

    def grow(self) -> None: ...

    def trim(self) -> None: ...


class WithCall(Protocol):
    def __call__(self, x: int) -> int: ...

    def reset(self) -> None: ...

    def step(self) -> None: ...


class Everything:
    name = "e"
    size = 1

    def __call__(self, x: int) -> int:
        return x

    def rename(self, to: str) -> None:
        pass

    def move(self, to: str) -> None:
        pass

    def grow(self) -> None:
        pass

    def trim(self) -> None:
        pass

    def reset(self) -> None:
        pass

    def step(self) -> None:
        pass


class Wire(asyncio.Protocol):
    def data_received(self, data: bytes) -> None:
        pass

    def eof_received(self) -> None:
        pass


class OtherWire:
    def data_received(self, data: bytes) -> None:
        pass

    def eof_received(self) -> None:
        pass


class Job(ABC):
    @abstractmethod
    def start(self) -> None: ...

    @abstractmethod
    def stop(self) -> None: ...


class Lookalike:
    def start(self) -> None:
        pass

    def stop(self) -> None:
        pass


def use_single(s: Single) -> None:
    s.close()


def use_property(p: WithProperty) -> None:
    p.rename("x")


def use_attribute(a: WithAttribute) -> None:
    a.grow()


def use_call(c: WithCall) -> None:
    c.reset()


def use_wire(w: Wire) -> None:
    w.data_received(b"")


def use_job(j: Job) -> None:
    j.start()
