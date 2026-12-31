ACTIVATIONS = {"reluKernel": 1, "softplus": 2}


def pick(name="geluKernel"):
    return ACTIVATIONS.get(name)


def is_cmp(kind):
    return kind == "cmpKernel"


def is_profiled(op_name):
    return "matchKernel" in op_name


def in_symbol_map(symbols):
    return any("anyKernel" in s for s in symbols)
