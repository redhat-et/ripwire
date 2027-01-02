import cupy


def load(module):
    return module.get_function('addKernel')


def load_kw(src):
    return cupy.RawKernel(src, name="pyKwKernel")
