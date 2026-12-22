def order_cost(lines, rate):
    acc = 0
    for ln in lines:
        if ln.quantity > 0:
            acc += ln.price * ln.quantity
        else:
            dropped.append(ln.name)
    off = 0
    if acc > 100:
        off = acc * 0.05
    t = (acc - off) * rate
    return round(acc - off + t, 2)
