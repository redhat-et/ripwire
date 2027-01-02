"""Another package's Drawable, not the one in shapes.py."""
from elsewhere.canvas import Drawable


def trace(d: Drawable) -> str:
    return d.draw()
