def sw(x):
    r = 0
    match x:
        case 1:
            r = 10
        case 2:
            r = 20
        case 3:
            r = 30
        case _:
            r = 0
    return r


def bo(a, b, c):
    if a and b or c:
        return 1
    return 0


def te(a):
    return 1 if a else 2


def nl(xs, ys):
    n = 0
    for i in xs:
        for j in ys:
            if i == j:
                n += 1
    return n


def t2(f, g):
    try:
        f()
    except ValueError:
        g()
    except KeyError:
        g()


def co(xs, a):
    return [y for y in xs if y > a]


def tc(f, g):
    try:
        f()
    except ValueError:
        g()
