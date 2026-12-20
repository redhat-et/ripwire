def tp2(items, tax_rate):
    subtotal = 0
    for match in items:
        if match.quantity > 0:
            subtotal += match.price * match.quantity
        else:
            skipped.append(match.name)
    discount = 0
    if subtotal > 100:
        discount = subtotal * 0.05
    tax = (subtotal - discount) * tax_rate
    return round(subtotal - discount + tax, 2)
