class Command:
    def serve(self):
        return self.handler()

    def handler(self):
        return 0
