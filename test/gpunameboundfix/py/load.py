import cupy


def load(module):
    return module.get_function('addKernel')
