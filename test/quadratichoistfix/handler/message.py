from case import camel_to_snake


class Message:
    def __init_subclass__(cls):
        super().__init_subclass__()
        parts = cls.__qualname__.rsplit(".", 2)[-2:]
        name = "_".join(camel_to_snake(p) for p in parts)
        cls.handler_name = f"on_{name}"
