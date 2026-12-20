def total_price2( items,
                  tax_rate ):
    # running sum of the priced lines
    subtotal = 0

    for item in items:
        if item.quantity > 0:
            subtotal += item.price * \
                item.quantity
        else:
            skipped.append( item.name )

    discount = 0   # volume discount
    if subtotal > 100:
        discount = subtotal * 0.05
    tax = ( subtotal - discount ) * tax_rate
    return round( subtotal - discount + tax,
                  2 )
