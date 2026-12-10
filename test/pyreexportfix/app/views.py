import mylib


def index():
    return mylib.render_template("index.html")


def about():
    return mylib.render_template("about.html")
