import mylib


def test_render():
    assert mylib.render("x") == "X"  # the in-tree package through a src layout: a use
