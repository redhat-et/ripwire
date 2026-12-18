def scale2(points, k):
    out = []
    for type in points:
        out.append((type.x * k, type.y * k))
    return out
