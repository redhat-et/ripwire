class Pump:
    def post_message(self, message):
        self._queue.append(message)
        return True

    def _on_message(self, message):
        handler_name = message.handler_name
        for method in self._get_dispatch_methods(handler_name, message):
            method(message)

    def _get_dispatch_methods(self, method_name, message):
        found = []
        for cls in self.__class__.__mro__:
            bound = cls.__dict__.get(method_name)
            found.append(bound.__get__(self, cls) if bound is not None else None)
        return [b for b in found if b is not None]
