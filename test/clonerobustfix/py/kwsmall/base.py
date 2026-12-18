def scale(points, k):
    out = []
    for p in points:
        out.append((p.x * k, p.y * k))
    return out
