import mylib
from somewhere_unknown import make

mylib = make()


def uses_rebound_module():
    return mylib.render_template("r.html")
