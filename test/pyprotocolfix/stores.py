"""One Protocol, spelled across the module: qualified import, docstrings, keyword-only and defaulted parameters."""
import typing_extensions as te
from abc import abstractmethod
from functools import cached_property


class Store(te.Protocol):
    """What the cache needs."""

    def get(self, key: str, default: str = "") -> str:
        """The value of `key`."""
        ...

    @abstractmethod
    def put(self, key: str, value: str, *, ttl: int = 0) -> None:
        raise NotImplementedError

    def __init__(self, name: str) -> None: ...


class MemStore:
    def get(self, key: str, default: str = "") -> str:
        return default

    def put(self, key: str, value: str, *, ttl: int = 0) -> None:
        pass


class LooseStore:
    def get(self, key, default=None, *rest):
        return default

    def put(self, *args, **kwargs):
        pass


class StaticStore:
    @staticmethod
    def get(key: str, default: str = "") -> str:
        return default

    @classmethod
    def put(cls, key: str, value: str, ttl: int = 0) -> None:
        pass


# near misses: every name is there, the calls Store promises are not
class ShortStore:
    def get(self) -> str:
        return ""

    def put(self, key: str, value: str, *, ttl: int = 0) -> None:
        pass


class NeedyStore:
    def get(self, key: str, default: str, region: str) -> str:
        return default

    def put(self, key: str, value: str, *, ttl: int = 0) -> None:
        pass


class NoTtlStore:
    def get(self, key: str, default: str = "") -> str:
        return default

    def put(self, key: str, value: str) -> None:
        pass


class AsyncStore:
    async def get(self, key: str, default: str = "") -> str:
        return default

    async def put(self, key: str, value: str, *, ttl: int = 0) -> None:
        pass


class PropStore:
    @cached_property
    def get(self) -> str:
        return ""

    def put(self, key: str, value: str, *, ttl: int = 0) -> None:
        pass


class AbstractStore:
    @abstractmethod
    def get(self, key: str, default: str = "") -> str:
        raise NotImplementedError

    @abstractmethod
    def put(self, key: str, value: str, *, ttl: int = 0) -> None:
        raise NotImplementedError


def load(s: Store) -> str:
    return s.get("k")
