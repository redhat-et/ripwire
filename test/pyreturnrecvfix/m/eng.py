from typing import Optional, Protocol, Self, TypeVar, Union

T = TypeVar("T")


class Engine:
    def step(self):
        return 1


class Sub(Engine):
    pass


class Proto(Protocol):
    def step(self): ...


class Solo:
    def step(self):
        return 3

    @classmethod
    def create(cls) -> Self:
        return cls()


class Base:
    def step(self):
        return 4

    @classmethod
    def create(cls) -> Self:
        return cls()


class Derived(Base):
    def step(self):
        return 5


def make() -> Engine:
    return Engine()


def make_str() -> "Engine":
    return Engine()


def make_opt() -> Optional[Engine]:
    return Engine()


def make_sub() -> Sub:
    return Sub()


async def amake() -> Engine:
    return Engine()


def make_union() -> Union[Engine, Solo]:
    return Engine()


def make_t(x: T) -> T:
    return x


def make_proto() -> Proto:
    return Engine()


def make_local() -> Engine:
    return Engine()
