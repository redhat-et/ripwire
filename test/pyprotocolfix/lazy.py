"""The Protocol is imported for the type checker alone."""
from __future__ import annotations

from typing import TYPE_CHECKING

if TYPE_CHECKING:
    from shapes import Drawable


def lazy(d: Drawable) -> str:
    return d.draw()
