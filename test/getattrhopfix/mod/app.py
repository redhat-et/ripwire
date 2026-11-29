"""An app that imports a widget from the lazy package."""

from widgets import Button


def build_app():
    """Build the app: the Button import goes through the lazy widget package."""
    return Button()
