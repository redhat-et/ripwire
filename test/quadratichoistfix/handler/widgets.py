from message import Message
from pump import Pump


class Tick(Message):
    pass


class Clock(Pump):
    def tick(self):
        self.post_message(Tick())


class Form(Pump):
    def on_tick(self, m):
        return m
