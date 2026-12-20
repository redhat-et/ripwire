def total_price2(items, tax_rate):
    subtotal = 0
    for item in items:
        if item.quantity > 0:
            line_total = item.price * item.quantity
            subtotal += line_total
        else:
            skipped.append(item.name)
    discount = 0
    if subtotal > 100:
        discount = subtotal * 0.05
    net = subtotal - discount
    tax = net * tax_rate
    return round(net + tax, 2)
