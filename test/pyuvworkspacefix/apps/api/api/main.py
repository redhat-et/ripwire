from shared import MyModel


def handler():
    return MyModel().dump()
