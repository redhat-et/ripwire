class Other:
    def step(self):
        return 2

    def run(self):
        return 2


def make_other() -> Other:
    return Other()


def make_local() -> Other:
    return Other()
