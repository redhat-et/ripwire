#include <cuda.h>

static CUfunction loadNamed(CUmodule mod, const char *name)
{
    CUfunction f = nullptr;
    cuModuleGetFunction(&f, mod, name);
    return f;
}

CUfunction loadWrapped(CUmodule mod)
{
    return loadNamed(mod, "wrapKernel");
}
