from m.eng import Engine, Solo, Base, make, make_str, make_opt, make_sub, amake, make_union, make_t, make_proto
from m.other import make_other


def drive(e: Engine):
    return e.step()


def drive2():
    return make().step()


def drive3():
    eng = make()
    return eng.step()


def fwd():
    eng = make_str()
    return eng.step()


def opt():
    eng = make_opt()
    return eng.step()


def mro():
    return make_sub().step()


async def awaited():
    eng = await amake()
    return eng.step()


async def awaited2():
    return (await amake()).step()


def selfsolo():
    return Solo.create().step()


def union():
    eng = make_union()
    return eng.step()


def tvar():
    eng = make_t(1)
    return eng.step()


def proto():
    eng = make_proto()
    return eng.step()


def reassigned(flag):
    eng = make()
    if flag:
        eng = make_other()
    return eng.step()


def notawaited():
    eng = amake()
    return eng.step()


def nomethod():
    return make().run()


def selfbase():
    return Base.create().step()


def localimp():
    from m.eng import make_local

    return make_local().step()
