try:
    from .primary import render_twin
except ImportError:
    from .fallback import render_twin
