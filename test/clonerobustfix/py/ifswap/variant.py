def total_price2(items, tax_rate):
    subtotal = 0
    for item in items:
        if not item.quantity > 0:
            skipped.append(item.name)
        else:
            subtotal += item.price * item.quantity
    discount = 0
    if subtotal > 100:
        discount = subtotal * 0.05
    tax = (subtotal - discount) * tax_rate
    return round(subtotal - discount + tax, 2)
