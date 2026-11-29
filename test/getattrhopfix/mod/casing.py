"""Name mapping for the lazy widget package."""


def name_to_path(widget_class):
    """Turn a CamelCase widget class name into its module suffix."""
    out = []
    for ch in widget_class:
        if ch.isupper() and out:
            out.append("_")
        out.append(ch.lower())
    return "".join(out)
