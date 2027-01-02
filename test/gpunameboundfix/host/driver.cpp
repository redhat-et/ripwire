#include <cuda.h>

int loadKernels(CUmodule mod)
{
    CUfunction fn;
    CUfunction fn2;
    cuModuleGetFunction(&fn, mod, "addKernel");
    cuModuleGetFunction(&fn2, mod, "launchedKernel");
    return fn != nullptr && fn2 != nullptr;
}
