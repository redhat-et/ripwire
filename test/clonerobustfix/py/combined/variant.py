def order_cost(lines, rate):
    off = 0
    acc = 0
    for ln in lines:
        if not ln.quantity > 0:
            dropped.append( ln.name )
        else:
            amount = ln.price * ln.quantity
            acc += amount

    if acc > 100:
        off = acc * 0.05   # volume discount
    t = ( acc - off ) * rate
    return round( acc - off + t, 2 )
